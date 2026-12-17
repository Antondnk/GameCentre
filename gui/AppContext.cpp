#include "AppContext.h"

#include <QMessageBox>
#include <QStringList>
#include <QWidget>

#include <algorithm>

#include "Exceptions.h"
#include "GuiUtils.h"
#include "TimeUtils.h"

AppContext::AppContext(gc::GameCenter& center_ref, std::shared_ptr<gc::User> user_ptr, std::string dir)
    : center(center_ref), user(std::move(user_ptr)), data_dir(std::move(dir)) {
    settings_path = settings_file_path(data_dir);
    settings = AppSettings::load(settings_path);
}

void AppContext::refresh_all() const {
    if (on_refresh_all) {
        on_refresh_all();
    }
}

void AppContext::resources_changed() const {
    if (on_resources_changed) {
        on_resources_changed();
    }
}

void AppContext::run_guarded(QWidget* parent, const std::function<void()>& action) const {
    try {
        action();
    } catch (const gc::GameCenterException& error) {
        QMessageBox::warning(parent, "Ошибка", qs(error.what()));
    }
}

void AppContext::commit(QWidget* parent) const {
    try {
        center.save_all(data_dir);
    } catch (const std::exception& error) {
        QMessageBox::warning(parent, "Ошибка сохранения", qs(error.what()));
    }
}

void AppContext::note(const QString& text) const {
    center.log_activity(gc::timeutil::now_minutes(), "[" + user->login() + "] " + text.toStdString());
}

QString AppContext::data_path(const QString& file_name) const {
    return QString::fromStdString(data_dir) + "/" + file_name;
}

std::vector<std::shared_ptr<gc::Booking>> AppContext::visible_bookings() const {
    // Клиент видит только свои брони; чужие доступны только персоналу.
    std::vector<std::shared_ptr<gc::Booking>> shown;
    for (const auto& booking : center.bookings().values()) {
        if (!is_client() || booking->client_id() == user->id()) {
            shown.push_back(booking);
        }
    }
    std::sort(shown.begin(), shown.end(),
              [](const std::shared_ptr<gc::Booking>& a, const std::shared_ptr<gc::Booking>& b) {
                  return a->slot().start() < b->slot().start();
              });
    return shown;
}

QString AppContext::booking_resource_names(const gc::Booking& booking) const {
    QStringList names;
    for (const int id : booking.resource_ids()) {
        const auto resource = center.resources().find(id);
        names << (resource ? qs(resource->name()) : QString("(удалён)"));
    }
    return names.join(", ");
}
