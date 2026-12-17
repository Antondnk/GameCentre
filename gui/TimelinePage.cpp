#include "TimelinePage.h"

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


TimelinePage::TimelinePage(AppContext& ctx, BookingActions& actions, QWidget* parent)
    : BasePage(ctx, parent),
      actions_(actions) {
    build();
}

void TimelinePage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* top = new QHBoxLayout();
    auto* previous = new QPushButton("←", page);
    auto* next = new QPushButton("→", page);
    auto* today = new QPushButton("Сегодня", page);
    timeline_date_ = new QDateEdit(QDate::currentDate(), page);
    timeline_date_->setCalendarPopup(true);
    timeline_date_->setDisplayFormat("dd.MM.yyyy");
    top->addWidget(previous);
    top->addWidget(timeline_date_);
    top->addWidget(next);
    top->addWidget(today);
    top->addStretch();
    if (is_client()) {
        auto* book = new QPushButton("+ Забронировать", page);
        book->setObjectName("accent");
        connect(book, &QPushButton::clicked, this, [this] { actions_.book_clicked(-1); });
        top->addWidget(book);
    }
    layout->addLayout(top);

    timeline_ = new TimelineView(center_, page);
    timeline_->set_viewer(user_->id(), is_client());
    timeline_->set_day(to_day_index(QDate::currentDate()));
    timeline_->set_booking_handler([this](int id) { actions_.open_booking(id); });
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setWidget(timeline_);
    layout->addWidget(scroll, 3);

    auto* legend = new QLabel(
        "<span style='color:#3b5bdb'>■</span> бронь &nbsp;&nbsp; "
        "<span style='color:#7c4dff'>■</span> мероприятие &nbsp;&nbsp; "
        "<span style='color:#e53935'>■</span> идёт сеанс &nbsp;&nbsp; "
        "<span style='color:#6e748c'>■</span> обслуживание &nbsp;&nbsp; "
        "<span style='color:#ef5350'>|</span> текущее время",
        page);
    legend->setObjectName("muted");
    layout->addWidget(legend);

    auto* hint = new QLabel(is_client() ? "Ваши брони. Щёлкните по брони на шкале или дважды по строке таблицы, чтобы изменить или отменить её."
                                        : "Все брони. Щёлкните по брони на шкале или дважды по строке таблицы, чтобы изменить или отменить её.",
                            page);
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    bookings_table_ = make_table(page, {"№", "Тип", "Клиент", "Ресурсы", "Время", "Стоимость"});
    layout->addWidget(bookings_table_, 2);
    connect(bookings_table_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (bookings_table_->item(row, 0) != nullptr) {
            actions_.open_booking(bookings_table_->item(row, 0)->text().toInt());
        }
    });
    auto* actions = new QHBoxLayout();
    actions->addStretch();
    auto* edit = new QPushButton("Изменить выбранную", page);
    auto* cancel = new QPushButton("Отменить выбранную", page);
    cancel->setObjectName("danger");
    connect(edit, &QPushButton::clicked, this, [this] { actions_.edit_selected(bookings_table_); });
    connect(cancel, &QPushButton::clicked, this, [this] { actions_.cancel_selected(bookings_table_); });
    actions->addWidget(edit);
    actions->addWidget(cancel);
    layout->addLayout(actions);

    connect(timeline_date_, &QDateEdit::dateChanged, this,
            [this](const QDate& date) { timeline_->set_day(to_day_index(date)); });
    connect(previous, &QPushButton::clicked, this,
            [this] { timeline_date_->setDate(timeline_date_->date().addDays(-1)); });
    connect(next, &QPushButton::clicked, this,
            [this] { timeline_date_->setDate(timeline_date_->date().addDays(1)); });
    connect(today, &QPushButton::clicked, this, [this] { timeline_date_->setDate(QDate::currentDate()); });

}

void TimelinePage::refresh_bookings() {
    const auto shown = ctx_.visible_bookings();
    bookings_table_->setRowCount(static_cast<int>(shown.size()));
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const auto& booking = shown[i];
        const int row = static_cast<int>(i);
        const auto owner = center_.users().find(booking->client_id());

        set_cell(bookings_table_, row, 0, QString::number(booking->id()));
        set_cell(bookings_table_, row, 1, qs(booking->title()));
        set_cell(bookings_table_, row, 2, owner ? qs(owner->login()) : QString::number(booking->client_id()));
        set_cell(bookings_table_, row, 3, ctx_.booking_resource_names(*booking));
        set_cell(bookings_table_, row, 4,
                 qs(gc::timeutil::format_datetime(booking->slot().start())) + " — " +
                     qs(gc::timeutil::format_datetime(booking->slot().end())));
        set_cell(bookings_table_, row, 5, money_text(booking->price()));
    }
}

void TimelinePage::refresh() {
    refresh_bookings();
    timeline_->reload();
}

void TimelinePage::tick() {
    timeline_->update();
}
