#include "EventPage.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

#include "Analytics.h"
#include "BookingActions.h"
#include "ChartWidget.h"
#include "Dialogs.h"
#include "Exceptions.h"
#include "GuiUtils.h"
#include "Icons.h"
#include "Report.h"
#include "Theme.h"
#include "TimeUtils.h"
#include "TimelineView.h"


EventPage::EventPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void EventPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* info = new QLabel(
        "Конструктор подбирает последовательность активностей (например, лазертаг → ПК-турнир → отдых) "
        "с учётом числа гостей, возраста, свободных зон и бюджета.",
        page);
    info->setObjectName("muted");
    info->setWordWrap(true);
    layout->addWidget(info);

    auto* form = new QFormLayout();
    guests_spin_ = new QSpinBox(page);
    guests_spin_->setRange(1, 100);
    guests_spin_->setValue(8);
    age_spin_ = new QSpinBox(page);
    age_spin_->setRange(1, 99);
    age_spin_->setValue(12);
    budget_spin_ = new QDoubleSpinBox(page);
    budget_spin_->setRange(1.0, 100000.0);
    budget_spin_->setDecimals(2);
    budget_spin_->setValue(300.0);
    budget_spin_->setSuffix(" BYN");
    start_edit_ = new QDateTimeEdit(QDateTime::currentDateTime().addDays(1), page);
    start_edit_->setTime(QTime(14, 0));
    start_edit_->setCalendarPopup(true);
    start_edit_->setMinimumDateTime(QDateTime::currentDateTime());
    start_edit_->setDisplayFormat("yyyy-MM-dd HH:mm");
    stages_spin_ = new QSpinBox(page);
    stages_spin_->setRange(1, 5);
    stages_spin_->setValue(3);

    form->addRow("Количество гостей:", guests_spin_);
    form->addRow("Средний возраст:", age_spin_);
    form->addRow("Бюджет:", budget_spin_);
    form->addRow("Начало праздника:", start_edit_);
    form->addRow("Количество этапов (по часу):", stages_spin_);
    layout->addLayout(form);

    auto* generate = new QPushButton("Подобрать программу", page);
    generate->setObjectName("accent");
    connect(generate, &QPushButton::clicked, this, [this] { on_generate_event_clicked(); });
    layout->addWidget(generate);

    timeline_table_ = make_table(page, {"Время", "Активность", "Ресурсы", "Стоимость"});
    layout->addWidget(timeline_table_, 1);
    timeline_summary_ = new QLabel(page);
    timeline_summary_->setObjectName("sectionTitle");
    layout->addWidget(timeline_summary_);

    book_event_button_ = new QPushButton("Забронировать мероприятие", page);
    book_event_button_->setEnabled(false);
    connect(book_event_button_, &QPushButton::clicked, this, [this] { on_book_event_clicked(); });
    layout->addWidget(book_event_button_);
}

void EventPage::on_generate_event_clicked() {
    run_guarded([this] {
        gc::EventRequest request;
        request.guests = guests_spin_->value();
        request.avg_age = age_spin_->value();
        request.budget = gc::Money::from_double(budget_spin_->value());
        request.start_minute = to_minutes(start_edit_->dateTime());
        request.slots_count = stages_spin_->value();

        generated_timeline_.reset();
        book_event_button_->setEnabled(false);
        timeline_table_->setRowCount(0);
        timeline_summary_->clear();

        const gc::EventTimeline timeline = center_.generate_event_timeline(request);
        generated_request_ = request;
        generated_timeline_ = timeline;

        timeline_table_->setRowCount(static_cast<int>(timeline.items.size()));
        for (std::size_t i = 0; i < timeline.items.size(); ++i) {
            const gc::TimelineItem& item = timeline.items[i];
            const int row = static_cast<int>(i);
            QString resources = qs(center_.resources().get(item.resource_ids.front())->name());
            if (item.resource_ids.size() > 1) {
                resources += " и ещё " + QString::number(item.resource_ids.size() - 1);
            }
            set_cell(timeline_table_, row, 0,
                     qs(gc::timeutil::format_datetime(item.slot.start())) + " (" +
                         QString::number(item.slot.duration()) + " мин)");
            set_cell(timeline_table_, row, 1, qs(item.activity));
            set_cell(timeline_table_, row, 2, resources);
            set_cell(timeline_table_, row, 3, money_text(item.cost));
        }
        timeline_summary_->setText("Без скидки: " + money_text(timeline.base_total) + "   ·   скидка " +
                                   QString::number(timeline.discount_percent) + "%   ·   к оплате: " +
                                   money_text(timeline.total));
        book_event_button_->setEnabled(true);
    });
}

void EventPage::on_book_event_clicked() {
    run_guarded([this] {
        if (!generated_timeline_) {
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Мероприятие", "Название мероприятия:",
                                                   QLineEdit::Normal, "День рождения", &ok);
        if (!ok || name.trimmed().isEmpty()) {
            return;
        }
        const auto booking = center_.create_event_booking(user_->id(), name.toStdString(), *generated_timeline_,
                                                          generated_request_.guests, generated_request_.avg_age,
                                                          gc::timeutil::now_minutes());
        generated_timeline_.reset();
        book_event_button_->setEnabled(false);
        commit();
        refresh_all();
        QMessageBox::information(this, "Мероприятие забронировано",
                                 "Бронь №" + QString::number(booking->id()) + ", списано: " +
                                     money_text(booking->price()));
    });
}
