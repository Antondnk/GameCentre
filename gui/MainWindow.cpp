#include "MainWindow.h"

#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStringList>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "Analytics.h"
#include "ChartWidget.h"
#include "Dialogs.h"
#include "Exceptions.h"
#include "GuiUtils.h"
#include "Icons.h"
#include "Theme.h"
#include "TimeUtils.h"
#include "TimelineView.h"

namespace {

QString zone_button_style(gc::ResourceStatus status) {
    const Palette& palette = current_palette();
    const QString color = status_color_hex(static_cast<int>(status));
    return "QPushButton { background-color: " + palette.panel + "; border: 2px solid " + color +
           "; border-radius: 12px; color: " + palette.text + "; font-weight: bold; text-align: left; padding: 6px 10px; }"
           "QPushButton:hover { background-color: " + palette.hover + "; }";
}

}  // namespace

// ---------------------------------------------------------------- каркас окна

MainWindow::MainWindow(gc::GameCenter& center, std::shared_ptr<gc::User> user, std::string data_dir,
                       QWidget* parent)
    : QMainWindow(parent), center_(center), user_(std::move(user)), data_dir_(std::move(data_dir)) {
    settings_path_ = settings_file_path(data_dir_);
    settings_ = AppSettings::load(settings_path_);
    setWindowTitle("Информационная система игрового центра");
    resize(1360, 820);

    auto* central = new QWidget(this);
    auto* root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    sidebar_ = new QFrame(central);
    sidebar_->setObjectName("sidebar");
    sidebar_->setFixedWidth(240);
    nav_layout_ = new QVBoxLayout(sidebar_);
    nav_layout_->setContentsMargins(12, 8, 12, 12);
    nav_layout_->setSpacing(4);
    logo_label_ = new QLabel(settings_.club_name, sidebar_);
    logo_label_->setObjectName("logo");
    nav_layout_->addWidget(logo_label_);

    auto* content = new QWidget(central);
    auto* content_layout = new QVBoxLayout(content);
    content_layout->setContentsMargins(24, 16, 24, 16);
    content_layout->setSpacing(12);
    build_header(content_layout);
    stack_ = new QStackedWidget(content);
    content_layout->addWidget(stack_, 1);

    root->addWidget(sidebar_);
    root->addWidget(content, 1);
    setCentralWidget(central);

    build_dashboard_page();
    build_map_page();
    build_timeline_page();
    if (is_client()) {
        build_event_page();
        build_shop_page();
        build_profile_page();
    } else {
        build_clients_page();
        build_resources_page();
        build_stock_page();
        build_activity_page();
        if (is_owner()) {
            build_analytics_page();
            build_finance_page();
            build_reports_page();
        }
    }
    build_settings_page();
    nav_layout_->addStretch();

    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, [this] {
        refresh_hall_map();
        refresh_header();
        timeline_->update();
    });
    timer_->start(settings_.refresh_sec * 1000);

    show_page(0);
}

void MainWindow::build_header(QVBoxLayout* content_layout) {
    auto* header = new QHBoxLayout();
    page_title_ = new QLabel(this);
    page_title_->setObjectName("pageTitle");
    user_label_ = new QLabel(this);
    user_label_->setObjectName("chip");
    balance_label_ = new QLabel(this);
    balance_label_->setObjectName("chip");

    header->addWidget(page_title_);
    header->addStretch();
    header->addWidget(user_label_);
    if (is_client()) {
        header->addWidget(balance_label_);
        auto* deposit = new QPushButton("Пополнить", this);
        deposit->setObjectName("accent");
        connect(deposit, &QPushButton::clicked, this, [this] { on_deposit_clicked(); });
        header->addWidget(deposit);
    } else {
        balance_label_->hide();
    }
    auto* logout = new QPushButton("Выйти", this);
    connect(logout, &QPushButton::clicked, this, [this] {
        logout_requested_ = true;
        close();
    });
    header->addWidget(logout);
    content_layout->addLayout(header);
}

void MainWindow::add_page(const QString& title, const QString& icon_tag, QWidget* page) {
    const int index = stack_->addWidget(page);
    auto* button = new QPushButton("  " + title, sidebar_);
    button->setObjectName("navButton");
    button->setCheckable(true);
    button->setAutoExclusive(true);
    button->setIconSize(QSize(22, 22));
    nav_layout_->addWidget(button);
    nav_buttons_.push_back(button);
    page_titles_.push_back(title);
    page_icons_.push_back(icon_tag);
    connect(button, &QPushButton::clicked, this, [this, index] { show_page(index); });
}

void MainWindow::update_nav_icons() {
    const Palette& palette = current_palette();
    for (std::size_t i = 0; i < nav_buttons_.size(); ++i) {
        const bool active = static_cast<int>(i) == current_page_;
        nav_buttons_[i]->setIcon(
            make_icon(page_icons_[i], QColor(active ? palette.accent : palette.muted), 22));
    }
}

void MainWindow::show_page(int index) {
    current_page_ = index;
    stack_->setCurrentIndex(index);
    nav_buttons_[static_cast<std::size_t>(index)]->setChecked(true);
    page_title_->setText(page_titles_[static_cast<std::size_t>(index)]);
    update_nav_icons();
    refresh_all();
    // После показа страницы ширина области известна точно: подгоняем число колонок магазина.
    QTimer::singleShot(0, this, [this] {
        if (shop_grid_ != nullptr && stack_->currentWidget() == shop_page_ && shop_columns() != shop_cols_) {
            refresh_shop();
        }
    });
}

// ------------------------------------------------------------------ страницы

void MainWindow::build_dashboard_page() {
    auto* page = new QWidget(stack_);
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
    add_page("Рабочий стол", "DASH", page);
}

void MainWindow::build_map_page() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* legend = new QLabel(
        "<span style='color:#2ecc71'>●</span> свободен &nbsp;&nbsp; "
        "<span style='color:#ef5350'>●</span> занят &nbsp;&nbsp; "
        "<span style='color:#fbc02d'>●</span> забронирован &nbsp;&nbsp; "
        "<span style='color:#7b8094'>●</span> на обслуживании &nbsp;&nbsp;—&nbsp;&nbsp; "
        "нажмите на зону, чтобы увидеть характеристики и действия",
        page);
    legend->setObjectName("muted");
    layout->addWidget(legend);

    map_scroll_ = new QScrollArea(page);
    map_scroll_->setWidgetResizable(true);
    layout->addWidget(map_scroll_, 1);
    build_zone_buttons();
    add_page("Карта зала", "MAP", page);
}

// Пересоздаёт кнопки зон (вызывается при создании страницы и после добавления/удаления ресурсов).
void MainWindow::build_zone_buttons() {
    zone_buttons_.clear();
    zone_state_cache_.clear();
    auto* inner = new QWidget();
    auto* inner_layout = new QVBoxLayout(inner);

    std::map<std::string, std::pair<QGridLayout*, int>> grids;
    constexpr int kColumns = 4;
    for (const auto& resource : center_.resources().values()) {
        auto found = grids.find(resource->kind());
        if (found == grids.end()) {
            auto* box = new QGroupBox(qs(resource->kind()), inner);
            auto* grid = new QGridLayout(box);
            grid->setSpacing(10);
            inner_layout->addWidget(box);
            found = grids.emplace(resource->kind(), std::make_pair(grid, 0)).first;
        }
        auto* button = new QPushButton(inner);
        button->setMinimumSize(210, 78);
        button->setIconSize(QSize(40, 40));
        const int index = found->second.second++;
        found->second.first->addWidget(button, index / kColumns, index % kColumns);

        const int resource_id = resource->id();
        connect(button, &QPushButton::clicked, this, [this, resource_id] { on_zone_clicked(resource_id); });
        zone_buttons_[resource_id] = button;
    }
    inner_layout->addStretch();
    map_scroll_->setWidget(inner);
}

void MainWindow::build_timeline_page() {
    auto* page = new QWidget(stack_);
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
        connect(book, &QPushButton::clicked, this, [this] { on_book_clicked(-1); });
        top->addWidget(book);
    }
    layout->addLayout(top);

    timeline_ = new TimelineView(center_, page);
    timeline_->set_viewer(user_->id(), is_client());
    timeline_->set_day(to_day_index(QDate::currentDate()));
    timeline_->set_booking_handler([this](int id) { open_booking(id); });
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
            open_booking(bookings_table_->item(row, 0)->text().toInt());
        }
    });
    auto* actions = new QHBoxLayout();
    actions->addStretch();
    auto* edit = new QPushButton("Изменить выбранную", page);
    auto* cancel = new QPushButton("Отменить выбранную", page);
    cancel->setObjectName("danger");
    connect(edit, &QPushButton::clicked, this, [this] { on_edit_booking_clicked(); });
    connect(cancel, &QPushButton::clicked, this, [this] { on_cancel_booking_clicked(); });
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

    add_page("Бронирование", "CALENDAR", page);
}

void MainWindow::build_event_page() {
    auto* page = new QWidget(stack_);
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
    add_page("Конструктор праздника", "GIFT", page);
}

// ------------------------------------------------------------------ обновление

void MainWindow::refresh_all() {
    refresh_header();
    refresh_dashboard();
    refresh_hall_map();
    refresh_bookings();
    timeline_->reload();
    if (shop_grid_) {
        refresh_shop();
    }
    if (history_table_) {
        refresh_profile();
    }
    if (stock_table_) {
        refresh_stock();
    }
    if (clients_table_) {
        refresh_clients();
    }
    if (resources_table_) {
        refresh_resources();
    }
    if (transactions_table_) {
        refresh_transactions();
    }
    if (chart_days_) {
        refresh_analytics();
    }
    if (activity_edit_) {
        refresh_activity();
    }
}

void MainWindow::refresh_header() {
    user_label_->setText(qs(user_->full_name()) + "  ·  " + qs(gc::to_string(user_->get_role())));
    if (is_client()) {
        balance_label_->setText("Баланс: " + money_text(center_.get_client(user_->id())->balance()));
    }
}

void MainWindow::set_stat(const std::string& key, const QString& text) {
    const auto found = stat_values_.find(key);
    if (found != stat_values_.end()) {
        found->second->setText(text);
    }
}

std::vector<std::shared_ptr<gc::Booking>> MainWindow::visible_bookings() const {
    // Клиент видит только свои брони; чужие доступны только персоналу.
    std::vector<std::shared_ptr<gc::Booking>> shown;
    for (const auto& booking : center_.bookings().values()) {
        if (!is_client() || booking->client_id() == user_->id()) {
            shown.push_back(booking);
        }
    }
    std::sort(shown.begin(), shown.end(), [](const std::shared_ptr<gc::Booking>& a, const std::shared_ptr<gc::Booking>& b) {
        return a->slot().start() < b->slot().start();
    });
    return shown;
}

QString MainWindow::booking_resource_names(const gc::Booking& booking) const {
    QStringList names;
    for (const int id : booking.resource_ids()) {
        const auto resource = center_.resources().find(id);
        names << (resource ? qs(resource->name()) : QString("(удалён)"));
    }
    return names.join(", ");
}

QString MainWindow::data_path(const QString& file_name) const {
    return QString::fromStdString(data_dir_) + "/" + file_name;
}

void MainWindow::refresh_dashboard() {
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

    auto bookings = visible_bookings();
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
        set_cell(upcoming_table_, row, 2, booking_resource_names(*booking));
        set_cell(upcoming_table_, row, 3, owner ? qs(owner->full_name()) : QString::number(booking->client_id()));
    }
}

void MainWindow::refresh_hall_map() {
    const gc::Minutes now = gc::timeutil::now_minutes();
    center_.refresh_statuses(now);
    const Palette& palette = current_palette();
    for (const auto& entry : zone_buttons_) {
        const auto resource = center_.resources().find(entry.first);
        if (!resource) {
            continue;
        }
        const gc::ResourceStatus status = center_.get_device_status(entry.first, now);
        const QString text = qs(resource->name()) + "\n" + qs(gc::to_string(status)) + " · " +
                             money_text(resource->base_price()) + "/" + qs(resource->price_unit());
        const QString state = text + status_color_hex(static_cast<int>(status)) + palette.panel;
        if (zone_state_cache_[entry.first] == state) {
            continue;  // ничего не изменилось - не перерисовываем
        }
        zone_state_cache_[entry.first] = state;
        entry.second->setText(text);
        entry.second->setIcon(make_icon(icon_tag_for(*resource), QColor(status_color_hex(static_cast<int>(status))), 40));
        entry.second->setStyleSheet(zone_button_style(status));
    }
}

void MainWindow::refresh_bookings() {
    const auto shown = visible_bookings();
    bookings_table_->setRowCount(static_cast<int>(shown.size()));
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const auto& booking = shown[i];
        const int row = static_cast<int>(i);
        const auto owner = center_.users().find(booking->client_id());

        set_cell(bookings_table_, row, 0, QString::number(booking->id()));
        set_cell(bookings_table_, row, 1, qs(booking->title()));
        set_cell(bookings_table_, row, 2, owner ? qs(owner->login()) : QString::number(booking->client_id()));
        set_cell(bookings_table_, row, 3, booking_resource_names(*booking));
        set_cell(bookings_table_, row, 4,
                 qs(gc::timeutil::format_datetime(booking->slot().start())) + " — " +
                     qs(gc::timeutil::format_datetime(booking->slot().end())));
        set_cell(bookings_table_, row, 5, money_text(booking->price()));
    }
}

// ------------------------------------------------------------------ обработчики

void MainWindow::on_zone_clicked(int resource_id) {
    run_guarded([this, resource_id] {
        const auto resource = center_.resources().get(resource_id);
        const gc::Minutes now = gc::timeutil::now_minutes();
        const gc::ResourceStatus status = center_.get_device_status(resource_id, now);

        QMessageBox box(this);
        box.setWindowTitle(qs(resource->name()));
        box.setIconPixmap(make_icon_pixmap(icon_tag_for(*resource), QColor(current_palette().accent), 56));
        box.setText(qs(resource->describe()) + "\n\nТекущий статус: " + qs(gc::to_string(status)));

        QPushButton* first = nullptr;
        QPushButton* second = nullptr;
        if (is_client()) {
            first = box.addButton("Начать сеанс", QMessageBox::ActionRole);
            second = box.addButton("Забронировать", QMessageBox::ActionRole);
        } else {
            first = box.addButton(resource->is_available() ? "На обслуживание" : "Вернуть в работу",
                                  QMessageBox::ActionRole);
            second = box.addButton("Освободить", QMessageBox::ActionRole);
        }
        box.addButton("Закрыть", QMessageBox::RejectRole);
        box.exec();

        const QAbstractButton* clicked = box.clickedButton();
        if (clicked == first && is_client()) {
            bool ok = false;
            const int minutes = QInputDialog::getInt(this, "Сеанс", "Длительность, мин:", 60, 1, 600, 15, &ok);
            if (!ok) {
                return;
            }
            int guests = 1;
            if (resource->capacity() > 1) {
                guests = QInputDialog::getInt(this, "Сеанс", "Участников:", 1, 1, resource->capacity(), 1, &ok);
                if (!ok) {
                    return;
                }
            }
            start_session_on(resource_id, minutes, guests);
        } else if (clicked == second && is_client()) {
            on_book_clicked(resource_id);
        } else if (clicked == first) {
            center_.set_zone_maintenance(resource_id, resource->is_available());
            commit();
            refresh_all();
        } else if (clicked == second) {
            resource->release();
            commit();
            refresh_all();
        }
    });
}

void MainWindow::on_book_clicked(int preselected_resource_id) {
    run_guarded([this, preselected_resource_id] {
        BookingDialog dialog(center_, preselected_resource_id, this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        book_resource(dialog.resource_id(), dialog.start(), dialog.minutes(), dialog.guests());
    });
}

void MainWindow::book_resource(int resource_id, gc::Minutes start, int minutes, int guests) {
    const gc::TimeSlot slot(start, minutes);
    try {
        const auto booking = center_.create_booking(user_->id(), resource_id, slot, guests, gc::timeutil::now_minutes());
        commit();
        refresh_all();
        QMessageBox::information(this, "Бронь создана",
                                 "Бронь №" + QString::number(booking->id()) + ", списано: " +
                                     money_text(booking->price()));
    } catch (const gc::GameCenterException& error) {
        offer_alternatives(qs(error.what()), resource_id, slot, guests,
                           [this, minutes, guests](const gc::Alternative& choice) {
                               book_resource(choice.resource_id, choice.start, minutes, guests);
                           });
    }
}

void MainWindow::start_session_on(int resource_id, int minutes, int guests) {
    const gc::Minutes now = gc::timeutil::now_minutes();
    try {
        const gc::Money cost = center_.start_session(user_->id(), resource_id, minutes, guests, now);
        commit();
        refresh_all();
        QMessageBox::information(this, "Сеанс начат", "Списано: " + money_text(cost));
    } catch (const gc::GameCenterException& error) {
        offer_alternatives(qs(error.what()), resource_id, gc::TimeSlot(now, minutes), guests,
                           [this, minutes, guests](const gc::Alternative& choice) {
                               if (choice.start <= gc::timeutil::now_minutes() + 14) {
                                   start_session_on(choice.resource_id, minutes, guests);
                               } else {
                                   book_resource(choice.resource_id, choice.start, minutes, guests);
                               }
                           });
    }
}

// Показывает причину отказа и подходящие варианты: другое время или другой ресурс.
void MainWindow::offer_alternatives(const QString& error, int resource_id, const gc::TimeSlot& slot, int guests,
                                    const std::function<void(const gc::Alternative&)>& apply) {
    std::vector<gc::Alternative> options;
    try {
        options = center_.suggest_alternatives(user_->id(), resource_id, slot, guests);
    } catch (const gc::GameCenterException&) {
        options.clear();
    }
    if (options.empty()) {
        QMessageBox::warning(this, "Ошибка", error + "\n\nПодходящих вариантов на это время не найдено.");
        return;
    }

    const auto client = center_.get_client(user_->id());
    QStringList lines;
    for (const gc::Alternative& option : options) {
        const auto resource = center_.resources().get(option.resource_id);
        const gc::Money price = center_.quote(*client, *resource, gc::TimeSlot(option.start, slot.duration()), guests);
        lines << qs(resource->name()) + " (" + qs(resource->kind()) + ")  ·  " +
                     qs(gc::timeutil::format_datetime(option.start)) + "  ·  " + money_text(price) + "  ·  " +
                     qs(option.note);
    }
    AlternativesDialog dialog(error, lines, this);
    if (dialog.exec() != QDialog::Accepted || dialog.chosen() < 0) {
        return;
    }
    run_guarded([&] { apply(options[static_cast<std::size_t>(dialog.chosen())]); });
}

void MainWindow::on_deposit_clicked() {
    run_guarded([this] {
        bool ok = false;
        const double amount =
            QInputDialog::getDouble(this, "Пополнение баланса", "Сумма, BYN:", 10.0, 0.01, 100000.0, 2, &ok);
        if (!ok) {
            return;
        }
        center_.deposit(user_->id(), gc::Money::from_double(amount), gc::timeutil::now_minutes());
        commit();
        refresh_all();
    });
}

void MainWindow::on_cancel_booking_clicked() {
    const int id = selected_id(bookings_table_);
    if (id < 0) {
        QMessageBox::information(this, "Отмена брони", "Выберите бронь в таблице.");
        return;
    }
    run_guarded([this, id] { cancel_booking_by_id(id); });
}

void MainWindow::on_edit_booking_clicked() {
    const int id = selected_id(bookings_table_);
    if (id < 0) {
        QMessageBox::information(this, "Изменение брони", "Выберите бронь в таблице.");
        return;
    }
    run_guarded([this, id] { edit_booking_by_id(id); });
}

void MainWindow::cancel_booking_by_id(int booking_id) {
    const gc::Minutes now = gc::timeutil::now_minutes();
    const auto booking = center_.bookings().get(booking_id);
    if (booking->slot().start() <= now) {
        throw gc::InvalidInputException("Бронь уже началась, отмена невозможна");
    }
    const gc::Money refund = center_.refund_amount(booking_id, now);
    const QString question = "Отменить бронь №" + QString::number(booking_id) + "?\nВозврат: " + money_text(refund) +
                             " из " + money_text(booking->price()) +
                             "\n(≥ 24 ч до начала — 100 %, ≥ 2 ч — 50 %, позже — без возврата)";
    if (QMessageBox::question(this, "Отмена брони", question) != QMessageBox::Yes) {
        return;
    }
    const gc::Money paid_back = center_.cancel_booking(booking_id, is_client() ? user_->id() : -1, now);
    note("Отменена бронь #" + QString::number(booking_id));
    commit();
    refresh_all();
    QMessageBox::information(this, "Бронь отменена", "Возврат: " + money_text(paid_back));
}

void MainWindow::edit_booking_by_id(int booking_id) {
    const gc::Minutes now = gc::timeutil::now_minutes();
    const auto booking = center_.bookings().get(booking_id);
    if (is_client() && booking->client_id() != user_->id()) {
        throw gc::AccessDeniedException("Нельзя изменить чужую бронь");
    }
    if (std::dynamic_pointer_cast<gc::EventBooking>(booking)) {
        throw gc::InvalidInputException("Мероприятие нельзя изменить: отмените его и создайте заново");
    }
    if (booking->slot().start() <= now) {
        throw gc::InvalidInputException("Бронь уже началась, изменение невозможно");
    }
    BookingDialog dialog(center_, booking->resource_id(), this, booking.get());
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const gc::Money before = booking->price();
    center_.update_booking(booking_id, is_client() ? user_->id() : -1, gc::TimeSlot(dialog.start(), dialog.minutes()),
                           dialog.guests(), now);
    note("Изменена бронь #" + QString::number(booking_id));
    commit();
    refresh_all();
    QMessageBox::information(this, "Бронь изменена",
                             "Новая стоимость: " + money_text(booking->price()) + " (было " + money_text(before) + ")");
}

// Щелчок по брони (на шкале или в таблице): сведения и действия.
void MainWindow::open_booking(int booking_id) {
    run_guarded([this, booking_id] {
        const auto booking = center_.bookings().find(booking_id);
        if (!booking) {
            return;
        }
        if (is_client() && booking->client_id() != user_->id()) {
            QMessageBox::information(this, "Бронь", "Подробности чужой брони недоступны.");
            return;
        }
        const gc::Minutes now = gc::timeutil::now_minutes();
        const bool is_event = std::dynamic_pointer_cast<gc::EventBooking>(booking) != nullptr;
        const bool started = booking->slot().start() <= now;
        const auto owner = center_.users().find(booking->client_id());

        QString text = "<b>" + qs(booking->title()) + "</b> (№" + QString::number(booking->id()) + ")<br>" +
                       "Ресурсы: " + booking_resource_names(*booking) + "<br>" +
                       "Время: " + qs(gc::timeutil::format_datetime(booking->slot().start())) + " — " +
                       qs(gc::timeutil::format_datetime(booking->slot().end())) + "<br>" +
                       "Участников: " + QString::number(booking->guests()) + "<br>" +
                       "Стоимость: " + money_text(booking->price());
        if (!is_client() && owner) {
            text += "<br>Клиент: " + qs(owner->full_name());
        }
        if (started) {
            text += "<br><i>Бронь уже началась — изменить или отменить нельзя.</i>";
        }

        QMessageBox box(this);
        box.setWindowTitle("Бронь №" + QString::number(booking->id()));
        box.setTextFormat(Qt::RichText);
        box.setText(text);
        QPushButton* edit = nullptr;
        QPushButton* cancel = nullptr;
        if (!started) {
            if (!is_event) {
                edit = box.addButton("Изменить", QMessageBox::ActionRole);
            }
            cancel = box.addButton("Отменить бронь", QMessageBox::DestructiveRole);
        }
        box.addButton("Закрыть", QMessageBox::RejectRole);
        box.exec();
        if (edit != nullptr && box.clickedButton() == edit) {
            edit_booking_by_id(booking_id);
        } else if (cancel != nullptr && box.clickedButton() == cancel) {
            cancel_booking_by_id(booking_id);
        }
    });
}

void MainWindow::on_generate_event_clicked() {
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

void MainWindow::on_book_event_clicked() {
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

// ------------------------------------------------------------------ вспомогательное

void MainWindow::run_guarded(const std::function<void()>& action) {
    try {
        action();
    } catch (const gc::GameCenterException& error) {
        QMessageBox::warning(this, "Ошибка", qs(error.what()));
    }
}

void MainWindow::commit() {
    try {
        center_.save_all(data_dir_);
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Ошибка сохранения", qs(error.what()));
    }
}

void MainWindow::note(const QString& text) {
    center_.log_activity(gc::timeutil::now_minutes(), "[" + user_->login() + "] " + text.toStdString());
}

int MainWindow::selected_id(QTableWidget* table) {
    const int row = table->currentRow();
    if (row < 0 || table->item(row, 0) == nullptr) {
        return -1;
    }
    return table->item(row, 0)->text().toInt();
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    // Сетка карточек магазина подстраивается под ширину окна.
    if (shop_grid_ != nullptr && stack_ != nullptr && stack_->currentWidget() == shop_page_ &&
        shop_columns() != shop_cols_) {
        refresh_shop();
    }
}
