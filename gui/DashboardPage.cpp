#include "DashboardPage.h"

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


DashboardPage::DashboardPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void DashboardPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);  // одинаковые отступы между карточками, графиками и таблицей

    struct CardDef {
        const char* key;
        const char* caption;
        const char* color;
        const char* icon;
    };
    std::vector<CardDef> cards = {{"free", "Свободно", "#2ecc71", "MAP"},
                                  {"occupied", "Занято", "#ef5350", "PC"},
                                  {"booked", "Забронировано", "#fbc02d", "CALENDAR"},
                                  {"maintenance", "На обслуживании", "#9aa0b5", "SETTINGS"},
                                  {"today", "Броней на сегодня", "#4c6fff", "LIST"}};
    if (is_client()) {
        cards.push_back({"mine", "Мои брони", "#7c4dff", "STAR"});
        cards.push_back({"level", "Уровень", "#fbc02d", "STAR"});
    } else {
        cards.push_back({"clients", "Клиентов", "#7c4dff", "CLIENTS"});
        cards.push_back({"orders", "Покупок в магазине", "#fbc02d", "CART"});
    }
    if (is_owner()) {
        cards.push_back({"revenue", "Выручка", "#2ecc71", "COINS"});
    }

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(12);
    for (int column = 0; column < 4; ++column) {
        grid->setColumnStretch(column, 1);  // все карточки одной ширины
    }
    int index = 0;
    for (const CardDef& def : cards) {
        QLabel* value = nullptr;
        QFrame* card = make_card(page, QString::fromUtf8(def.caption), QString::fromUtf8(def.color),
                                 QString::fromUtf8(def.icon), &value);
        grid->addWidget(card, index / 4, index % 4);
        stat_values_[def.key] = value;
        ++index;
    }
    layout->addLayout(grid);

    auto* middle = new QHBoxLayout();
    middle->setSpacing(12);
    dash_revenue_chart_ = new ChartWidget(page);
    dash_revenue_chart_->setMinimumHeight(190);
    dash_hours_chart_ = new ChartWidget(page);
    dash_hours_chart_->setMinimumHeight(190);
    if (is_owner()) {
        dash_revenue_chart_->set_title("Выручка за 7 дней, BYN");
        middle->addWidget(dash_revenue_chart_, 1);
    } else {
        dash_revenue_chart_->hide();
    }
    dash_hours_chart_->set_title("Загрузка по часам (начало броней)");
    middle->addWidget(dash_hours_chart_, 1);
    layout->addLayout(middle);

    layout->addWidget(make_section_title("Ближайшие бронирования", page));
    upcoming_table_ = make_table(page, {"Начало", "Тип", "Ресурсы", "Клиент"});
    layout->addWidget(upcoming_table_, 1);
}

void DashboardPage::refresh() {
    const gc::Minutes now = gc::timeutil::now_minutes();
    int counts[4] = {0, 0, 0, 0};
    for (const auto& resource : center_.resources().values()) {
        const gc::ResourceStatus status = center_.get_device_status(resource->id(), now);
        ++counts[static_cast<int>(status)];
    }
    set_stat("free", QString::number(counts[static_cast<int>(gc::ResourceStatus::Free)]));
    set_stat("occupied", QString::number(counts[static_cast<int>(gc::ResourceStatus::Occupied)]));
    set_stat("booked", QString::number(counts[static_cast<int>(gc::ResourceStatus::Booked)]));
    set_stat("maintenance", QString::number(counts[static_cast<int>(gc::ResourceStatus::Maintenance)]));

    auto bookings = ctx_.visible_bookings();
    const gc::Minutes day_start = now / gc::kMinutesPerDay * gc::kMinutesPerDay;
    const gc::TimeSlot today(day_start, gc::kMinutesPerDay);
    int today_count = 0;
    for (const auto& booking : bookings) {
        if (booking->slot().overlaps(today)) {
            ++today_count;
        }
    }
    set_stat("today", QString::number(today_count));
    set_stat("mine", QString::number(bookings.size()));
    if (is_client()) {
        set_stat("level", qs(center_.loyalty_level(user_->id()).name));
    } else {
        int clients = 0;
        for (const auto& user : center_.users().values()) {
            if (user->get_role() == gc::Role::Client) {
                ++clients;
            }
        }
        set_stat("clients", QString::number(clients));
        set_stat("orders", QString::number(center_.orders().size()));
    }
    if (is_owner()) {
        set_stat("revenue", money_text(center_.transactions().total_revenue()));
    }

    // Графики рабочего стола.
    const gc::AnalyticsReport analytics = gc::compute_analytics(center_, now, 7);
    if (is_owner()) {
        std::vector<ChartWidget::Bar> bars;
        for (const gc::DailyValue& day : analytics.revenue_by_day) {
            const QDate date = QDate(1970, 1, 1).addDays(static_cast<int>(day.day));
            bars.push_back({date.toString("dd.MM"), day.value, QString::number(day.value, 'f', 1)});
        }
        dash_revenue_chart_->set_data(std::move(bars));
    }
    std::vector<ChartWidget::Bar> hours;
    for (int hour = 8; hour < 24; ++hour) {
        const int count = analytics.bookings_by_hour[static_cast<std::size_t>(hour)];
        hours.push_back({QString::number(hour), static_cast<double>(count), QString::number(count)});
    }
    dash_hours_chart_->set_data(std::move(hours));

    // Ближайшие (ещё не закончившиеся) брони по возрастанию времени начала.
    bookings.erase(std::remove_if(bookings.begin(), bookings.end(),
                                  [now](const std::shared_ptr<gc::Booking>& booking) {
                                      return booking->slot().end() <= now;
                                  }),
                   bookings.end());
    std::sort(bookings.begin(), bookings.end(),
              [](const std::shared_ptr<gc::Booking>& a, const std::shared_ptr<gc::Booking>& b) {
                  return a->slot().start() < b->slot().start();
              });
    const std::size_t rows = std::min<std::size_t>(bookings.size(), 8);
    upcoming_table_->setRowCount(static_cast<int>(rows));
    for (std::size_t i = 0; i < rows; ++i) {
        const auto& booking = bookings[i];
        const int row = static_cast<int>(i);
        const auto owner = center_.users().find(booking->client_id());
        set_cell(upcoming_table_, row, 0, qs(gc::timeutil::format_datetime(booking->slot().start())));
        set_cell(upcoming_table_, row, 1, qs(booking->title()));
        set_cell(upcoming_table_, row, 2, ctx_.booking_resource_names(*booking));
        set_cell(upcoming_table_, row, 3, owner ? qs(owner->full_name()) : QString::number(booking->client_id()));
    }
}

void DashboardPage::set_stat(const std::string& key, const QString& text) {
    const auto found = stat_values_.find(key);
    if (found != stat_values_.end()) {
        found->second->setText(text);
    }
}
