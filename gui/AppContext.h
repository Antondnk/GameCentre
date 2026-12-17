#pragma once

#include <QString>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "AppSettings.h"
#include "GameCenter.h"

class QWidget;

// Общий контекст приложения: ядро, текущий пользователь, настройки и общие сервисы
// (сохранение, журнал, сообщения об ошибках). Передаётся всем страницам окна.
class AppContext {
public:
    AppContext(gc::GameCenter& center_ref, std::shared_ptr<gc::User> user_ptr, std::string dir);

    gc::GameCenter& center;
    std::shared_ptr<gc::User> user;
    std::string data_dir;
    AppSettings settings;
    QString settings_path;

    // Обратные вызовы, которые устанавливает главное окно.
    std::function<void()> on_refresh_all;
    std::function<void()> on_resources_changed;

    bool is_client() const { return user->get_role() == gc::Role::Client; }
    bool is_owner() const { return user->get_role() == gc::Role::Owner; }

    void refresh_all() const;
    void resources_changed() const;

    // Выполняет действие; ошибки ядра показывает пользователю окном сообщения.
    void run_guarded(QWidget* parent, const std::function<void()>& action) const;
    // Сохраняет данные на диск.
    void commit(QWidget* parent) const;
    // Запись в журнал действий от имени текущего пользователя.
    void note(const QString& text) const;
    QString data_path(const QString& file_name) const;

    // Брони, которые вправе видеть пользователь (клиент - только свои), по возрастанию времени.
    std::vector<std::shared_ptr<gc::Booking>> visible_bookings() const;
    QString booking_resource_names(const gc::Booking& booking) const;
};
