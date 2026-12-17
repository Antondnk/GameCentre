#pragma once

#include <QString>
#include <QWidget>

#include <functional>
#include <memory>

#include "AppContext.h"

class QTableWidget;

// Базовый класс страницы главного окна. Каждая страница сама строит интерфейс,
// обновляет данные и обрабатывает свои действия; общие сервисы берёт из AppContext.
class BasePage : public QWidget {
    Q_OBJECT

public:
    BasePage(AppContext& ctx, QWidget* parent = nullptr);

    virtual QString title() const = 0;     // подпись в боковом меню и заголовок страницы
    virtual QString icon_tag() const = 0;  // тег значка (см. Icons.h)
    virtual void refresh() {}              // перечитать данные ядра и перерисовать
    virtual void tick() {}                 // периодическое обновление по таймеру

protected:
    bool is_client() const { return ctx_.is_client(); }
    bool is_owner() const { return ctx_.is_owner(); }
    void run_guarded(const std::function<void()>& action) { ctx_.run_guarded(this, action); }
    void commit() { ctx_.commit(this); }
    void note(const QString& text) { ctx_.note(text); }
    void refresh_all() { ctx_.refresh_all(); }
    QString data_path(const QString& file_name) const { return ctx_.data_path(file_name); }
    static int selected_id(QTableWidget* table);

    AppContext& ctx_;
    gc::GameCenter& center_;
    std::shared_ptr<gc::User> user_;
};
