#pragma once

#include <QMainWindow>
#include <QString>

#include <memory>
#include <string>
#include <vector>

#include "AppContext.h"
#include "BookingActions.h"
#include "GameCenter.h"

class BasePage;
class HallMapPage;
class QFrame;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;
class QVBoxLayout;

// Главное окно - только каркас: боковое меню, шапка и стопка страниц.
// Сами страницы (BasePage и наследники) строят интерфейс и работают с данными самостоятельно;
// набор страниц зависит от роли пользователя.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(gc::GameCenter& center, std::shared_ptr<gc::User> user, std::string data_dir,
               QWidget* parent = nullptr);

    bool logout_requested() const { return logout_requested_; }

private:
    void build_header(QVBoxLayout* content_layout);
    void create_pages();
    void add_page(BasePage* page);
    void show_page(int index);
    void update_nav_icons();
    void refresh_all();
    void refresh_header();
    void on_deposit_clicked();
    void on_settings_applied();

    AppContext ctx_;
    BookingActions actions_;
    bool logout_requested_ = false;

    QFrame* sidebar_ = nullptr;
    QVBoxLayout* nav_layout_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QLabel* logo_label_ = nullptr;
    QLabel* page_title_ = nullptr;
    QLabel* user_label_ = nullptr;
    QLabel* balance_label_ = nullptr;
    std::vector<QPushButton*> nav_buttons_;
    std::vector<BasePage*> pages_;
    HallMapPage* hall_map_ = nullptr;
    int current_page_ = 0;
    QTimer* timer_ = nullptr;
};
