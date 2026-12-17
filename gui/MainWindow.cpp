#include "MainWindow.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "ActivityPage.h"
#include "AnalyticsPage.h"
#include "BasePage.h"
#include "ClientsPage.h"
#include "DashboardPage.h"
#include "EventPage.h"
#include "FinancePage.h"
#include "GuiUtils.h"
#include "HallMapPage.h"
#include "Icons.h"
#include "ProfilePage.h"
#include "ReportsPage.h"
#include "ResourcesPage.h"
#include "SettingsPage.h"
#include "ShopPage.h"
#include "StockPage.h"
#include "Theme.h"
#include "TimeUtils.h"
#include "TimelinePage.h"

MainWindow::MainWindow(gc::GameCenter& center, std::shared_ptr<gc::User> user, std::string data_dir,
                       QWidget* parent)
    : QMainWindow(parent), ctx_(center, std::move(user), std::move(data_dir)), actions_(ctx_, this) {
    ctx_.on_refresh_all = [this] { refresh_all(); };
    ctx_.on_resources_changed = [this] {
        if (hall_map_ != nullptr) {
            hall_map_->rebuild_zones();
        }
    };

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
    logo_label_ = new QLabel(ctx_.settings.club_name, sidebar_);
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

    create_pages();
    nav_layout_->addStretch();

    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, [this] {
        for (BasePage* page : pages_) {
            page->tick();
        }
        refresh_header();
    });
    timer_->start(ctx_.settings.refresh_sec * 1000);

    show_page(0);
}

// Набор страниц зависит от роли: клиент, персонал или владелец.
void MainWindow::create_pages() {
    add_page(new DashboardPage(ctx_, stack_));
    hall_map_ = new HallMapPage(ctx_, actions_, stack_);
    add_page(hall_map_);
    add_page(new TimelinePage(ctx_, actions_, stack_));
    if (ctx_.is_client()) {
        add_page(new EventPage(ctx_, stack_));
        add_page(new ShopPage(ctx_, stack_));
        add_page(new ProfilePage(ctx_, stack_));
    } else {
        add_page(new ClientsPage(ctx_, stack_));
        add_page(new ResourcesPage(ctx_, stack_));
        add_page(new StockPage(ctx_, stack_));
        add_page(new ActivityPage(ctx_, stack_));
        if (ctx_.is_owner()) {
            add_page(new AnalyticsPage(ctx_, stack_));
            add_page(new FinancePage(ctx_, stack_));
            add_page(new ReportsPage(ctx_, stack_));
        }
    }
    auto* settings = new SettingsPage(ctx_, stack_);
    connect(settings, &SettingsPage::settings_applied, this, &MainWindow::on_settings_applied);
    add_page(settings);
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
    if (ctx_.is_client()) {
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

void MainWindow::add_page(BasePage* page) {
    const int index = stack_->addWidget(page);
    auto* button = new QPushButton("  " + page->title(), sidebar_);
    button->setObjectName("navButton");
    button->setCheckable(true);
    button->setAutoExclusive(true);
    button->setIconSize(QSize(22, 22));
    nav_layout_->addWidget(button);
    nav_buttons_.push_back(button);
    pages_.push_back(page);
    connect(button, &QPushButton::clicked, this, [this, index] { show_page(index); });
}

void MainWindow::update_nav_icons() {
    const Palette& palette = current_palette();
    for (std::size_t i = 0; i < nav_buttons_.size(); ++i) {
        const bool active = static_cast<int>(i) == current_page_;
        nav_buttons_[i]->setIcon(make_icon(pages_[i]->icon_tag(), QColor(active ? palette.accent : palette.muted), 22));
    }
}

void MainWindow::show_page(int index) {
    current_page_ = index;
    stack_->setCurrentIndex(index);
    nav_buttons_[static_cast<std::size_t>(index)]->setChecked(true);
    page_title_->setText(pages_[static_cast<std::size_t>(index)]->title());
    update_nav_icons();
    refresh_all();
}

void MainWindow::refresh_all() {
    refresh_header();
    for (BasePage* page : pages_) {
        page->refresh();
    }
}

void MainWindow::refresh_header() {
    user_label_->setText(qs(ctx_.user->full_name()) + "  ·  " + qs(gc::to_string(ctx_.user->get_role())));
    if (ctx_.is_client()) {
        balance_label_->setText("Баланс: " + money_text(ctx_.center.get_client(ctx_.user->id())->balance()));
    }
}

void MainWindow::on_deposit_clicked() {
    ctx_.run_guarded(this, [this] {
        bool ok = false;
        const double amount =
            QInputDialog::getDouble(this, "Пополнение баланса", "Сумма, BYN:", 10.0, 0.01, 100000.0, 2, &ok);
        if (!ok) {
            return;
        }
        ctx_.center.deposit(ctx_.user->id(), gc::Money::from_double(amount), gc::timeutil::now_minutes());
        ctx_.commit(this);
        refresh_all();
    });
}

// Настройки изменились: обновляем логотип, таймер, цвета зон и значки меню.
void MainWindow::on_settings_applied() {
    logo_label_->setText(ctx_.settings.club_name);
    timer_->start(ctx_.settings.refresh_sec * 1000);
    if (hall_map_ != nullptr) {
        hall_map_->invalidate_cache();
    }
    update_nav_icons();
    refresh_all();
}
