#include "GameCenter.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "EventPlanner.h"
#include "Exceptions.h"
#include "TimeUtils.h"
#include "Utils.h"

namespace gc {

namespace {

constexpr int kMinPasswordLength = 4;
constexpr int kAdultAge = 18;
constexpr std::size_t kMaxActivityLines = 5000;

std::string file_path(const std::string& directory, const std::string& name) {
    return (std::filesystem::path(directory) / name).string();
}

}  // namespace

// ------------------------------------------------------------ Пользователи

std::shared_ptr<User> GameCenter::find_user_by_login(const std::string& login) const {
    const auto found = users_.find_all([&](const User& user) { return user.login() == login; });
    return found.empty() ? nullptr : found.front();
}

void GameCenter::require_free_login(const std::string& login) const {
    if (find_user_by_login(util::sanitize_field(login))) {
        throw DuplicateItemException("Логин \"" + login + "\" уже занят");
    }
}

std::shared_ptr<User> GameCenter::authenticate(const std::string& login, const std::string& password) const {
    const auto user = find_user_by_login(login);
    if (!user || !user->check_password(password)) {
        throw AuthenticationException("Неверный логин или пароль");
    }
    return user;
}

std::shared_ptr<Client> GameCenter::register_client(const std::string& login, const std::string& password,
                                                    const std::string& full_name, long long birth_days) {
    if (util::sanitize_field(login).empty() || util::sanitize_field(full_name).empty()) {
        throw InvalidInputException("Логин и ФИО не могут быть пустыми");
    }
    require_free_login(login);
    if (static_cast<int>(password.size()) < kMinPasswordLength) {
        throw InvalidInputException("Пароль должен содержать не менее 4 символов");
    }
    const std::string salt = User::generate_salt();
    auto client = std::make_shared<Client>(users_.next_id(), login, salt, User::make_hash(salt, password),
                                           full_name, birth_days, Money(), 0);
    users_.add_item(client);
    return client;
}

std::shared_ptr<User> GameCenter::create_staff(Role role, const std::string& login,
                                               const std::string& password, const std::string& full_name) {
    require_free_login(login);
    if (static_cast<int>(password.size()) < kMinPasswordLength) {
        throw InvalidInputException("Пароль должен содержать не менее 4 символов");
    }
    const std::string salt = User::generate_salt();
    const std::string hash = User::make_hash(salt, password);
    std::shared_ptr<User> user;
    if (role == Role::Owner) {
        user = std::make_shared<Owner>(users_.next_id(), login, salt, hash, full_name);
    } else if (role == Role::Administrator) {
        user = std::make_shared<Administrator>(users_.next_id(), login, salt, hash, full_name);
    } else {
        throw InvalidInputException("Клиентов нужно создавать через register_client");
    }
    users_.add_item(user);
    return user;
}

std::shared_ptr<Client> GameCenter::get_client(int client_id) const {
    auto client = std::dynamic_pointer_cast<Client>(users_.get(client_id));
    if (!client) {
        throw ItemNotFoundException("Пользователь " + std::to_string(client_id) + " не является клиентом");
    }
    return client;
}

Role GameCenter::get_role(int user_id) const {
    return users_.get(user_id)->get_role();
}

// ----------------------------------------------------------------- Финансы

void GameCenter::deposit(int client_id, const Money& amount, Minutes now) {
    if (amount.cents() <= 0) {
        throw InvalidInputException("Сумма пополнения должна быть положительной");
    }
    const auto client = get_client(client_id);
    client->add_funds(amount);
    log_.record(client_id, now, TransactionType::Deposit, amount, "Пополнение баланса", "deposit");
    log_activity(now, "Пополнение: " + client->login() + " +" + amount.to_string());
}

void GameCenter::withdraw(int client_id, const Money& amount, const std::string& reason, Minutes now,
                          const std::string& category) {
    if (amount.cents() <= 0) {
        throw InvalidInputException("Сумма списания должна быть положительной");
    }
    get_client(client_id)->charge(amount);  // бросает InsufficientFundsException
    log_.record(client_id, now, TransactionType::Withdrawal, amount, reason, category);
}

Money GameCenter::quote(const Client& client, const Resource& resource, const TimeSlot& slot,
                        int guests) const {
    const Money base = resource.calculate_cost(slot, guests);
    return base * (1.0 - effective_discount(client) / 100.0);
}

// ---------------------------------------------------------------- Лояльность

Money GameCenter::total_spent(int client_id) const {
    Money total;
    for (const auto& [id, entry] : log_.entries()) {
        if (entry->client_id() != client_id) {
            continue;
        }
        if (entry->type() == TransactionType::Withdrawal) {
            total += entry->amount();
        } else if (entry->type() == TransactionType::Refund) {
            total -= entry->amount();
        }
    }
    return total;
}

LoyaltyLevel GameCenter::loyalty_level(int client_id) const {
    struct Tier {
        const char* name;
        long long threshold_cents;
        int discount;
    };
    static const Tier tiers[] = {{"Новичок", 0, 0}, {"Бронза", 10000, 3}, {"Серебро", 30000, 5}, {"Золото", 70000, 10}};
    constexpr std::size_t kTierCount = sizeof(tiers) / sizeof(tiers[0]);

    LoyaltyLevel level;
    level.spent = total_spent(client_id);
    std::size_t current = 0;
    for (std::size_t i = 0; i < kTierCount; ++i) {
        if (level.spent.cents() >= tiers[i].threshold_cents) {
            current = i;
        }
    }
    level.name = tiers[current].name;
    level.discount_percent = tiers[current].discount;
    if (current + 1 < kTierCount) {
        level.next_threshold = Money(tiers[current + 1].threshold_cents);
        level.next_name = tiers[current + 1].name;
    }
    return level;
}

int GameCenter::effective_discount(const Client& client) const {
    return std::max(client.discount_percent(), loyalty_level(client.id()).discount_percent);
}

// ----------------------------------------------------------------- Ресурсы

void GameCenter::add_resource(std::shared_ptr<Resource> resource) {
    resources_.add_item(std::move(resource));
}

void GameCenter::remove_resource(int resource_id) {
    const Minutes now = timeutil::now_minutes();
    for (const auto& booking : bookings_.values()) {
        const auto ids = booking->resource_ids();
        // Завершённые брони удалению ресурса не мешают.
        if (booking->slot().end() > now && std::find(ids.begin(), ids.end(), resource_id) != ids.end()) {
            throw ResourceUnavailableException("Нельзя удалить ресурс: есть текущие или будущие бронирования");
        }
    }
    resources_.remove_item(resource_id);
}

void GameCenter::set_resource_price(int resource_id, const Money& price) {
    resources_.get(resource_id)->set_base_price(price);
}

ResourceStatus GameCenter::get_device_status(int resource_id, Minutes now) const {
    const auto resource = resources_.get(resource_id);
    if (resource->status() == ResourceStatus::Free) {
        const TimeSlot probe(now, 1);
        for (const auto& booking : bookings_.values()) {
            if (booking->conflicts_with(resource_id, probe)) {
                return ResourceStatus::Booked;
            }
        }
    }
    return resource->status();
}

void GameCenter::set_device_status(int resource_id, ResourceStatus status) {
    resources_.get(resource_id)->set_status(status);
}

void GameCenter::set_zone_maintenance(int resource_id, bool enabled) {
    const auto resource = resources_.get(resource_id);
    if (enabled) {
        resource->set_status(ResourceStatus::Maintenance);
    } else if (resource->status() == ResourceStatus::Maintenance) {
        resource->release();
    }
}

void GameCenter::refresh_statuses(Minutes now) {
    for (const auto& resource : resources_.values()) {
        if (resource->status() == ResourceStatus::Occupied && resource->occupied_until() <= now) {
            resource->release();
        }
    }
}

bool GameCenter::is_resource_free(int resource_id, const TimeSlot& slot, int ignore_booking_id) const {
    const auto resource = resources_.get(resource_id);
    if (!resource->is_available()) {
        return false;
    }
    if (resource->status() == ResourceStatus::Occupied && slot.start() < resource->occupied_until()) {
        return false;
    }
    for (const auto& [id, booking] : bookings_) {
        if (id != ignore_booking_id && booking->conflicts_with(resource_id, slot)) {
            return false;
        }
    }
    return true;
}

// ------------------------------------------------------------------- Магазин

std::shared_ptr<Product> GameCenter::add_product(const std::string& name, const std::string& category,
                                                 const Money& price, int stock) {
    if (util::sanitize_field(name).empty() || price.cents() < 0 || stock < 0) {
        throw InvalidInputException("Укажите название товара, неотрицательные цену и остаток");
    }
    auto product = std::make_shared<Product>(products_.next_id(), name, category, price, stock);
    products_.add_item(product);
    return product;
}

void GameCenter::restock_product(int product_id, int quantity) {
    products_.get(product_id)->add_stock(quantity);
}

void GameCenter::remove_product(int product_id) {
    products_.remove_item(product_id);
}

Money GameCenter::buy_product(int client_id, int product_id, int quantity, Minutes now) {
    if (quantity < 1) {
        throw InvalidInputException("Количество должно быть не меньше 1");
    }
    const auto client = get_client(client_id);
    const auto product = products_.get(product_id);
    if (product->stock() < quantity) {
        throw OutOfStockException("Товара \"" + product->name() + "\" недостаточно: осталось " +
                                  std::to_string(product->stock()));
    }
    const Money total = product->price() * (quantity * (1.0 - effective_discount(*client) / 100.0));
    withdraw(client_id, total, "Покупка: " + product->name() + " x" + std::to_string(quantity), now, "shop");
    product->remove_stock(quantity);
    orders_.add_item(std::make_shared<Order>(orders_.next_id(), client_id, now, product->name(),
                                             product->category(), quantity, total));
    log_activity(now, "Покупка: " + client->login() + " - " + product->name() + " x" + std::to_string(quantity) +
                          " (" + total.to_string() + ")");
    return total;
}

// ------------------------------------------------------ Возрастные правила

void GameCenter::check_age_validity(const Client& client, const TimeSlot& slot) {
    const int age = client.age_on(slot.start() / kMinutesPerDay);
    if (age < kAdultAge && slot.touches_night()) {
        throw AgeValidationException("Клиентам младше 18 лет нельзя находиться в центре с 23:00 до 06:00");
    }
}

void GameCenter::validate_zone_age(int age, const Resource& resource) {
    if (!resource.allows_age(age)) {
        throw AgeValidationException("Возраст " + std::to_string(age) + " не подходит для \"" +
                                     resource.name() + "\" (допустимо " + std::to_string(resource.min_age()) +
                                     "-" + std::to_string(resource.max_age()) + ")");
    }
}

// ------------------------------------------------------ Сеансы и брони

void GameCenter::require_future(const TimeSlot& slot, Minutes now) {
    if (slot.start() < now) {
        throw InvalidInputException("Время начала уже прошло");
    }
}

Money GameCenter::start_session(int client_id, int resource_id, int minutes, int guests, Minutes now) {
    const auto client = get_client(client_id);
    const auto resource = resources_.get(resource_id);
    const TimeSlot slot(now, minutes);

    if (guests < 1 || guests > resource->capacity()) {
        throw InvalidInputException("Количество участников должно быть от 1 до " +
                                    std::to_string(resource->capacity()));
    }
    if (!resource->is_available()) {
        throw ResourceUnavailableException("Ресурс \"" + resource->name() + "\" на обслуживании");
    }
    validate_zone_age(client->age_on(now / kMinutesPerDay), *resource);
    check_age_validity(*client, slot);
    if (!is_resource_free(resource_id, slot)) {
        throw BookingConflictException("Ресурс \"" + resource->name() + "\" занят или забронирован");
    }

    const Money cost = quote(*client, *resource, slot, guests);
    withdraw(client_id, cost, "Сеанс: " + resource->name(), now, "session");
    resource->occupy_until(slot.end());
    log_activity(now, "Сеанс: " + client->login() + " - " + resource->name() + " на " + std::to_string(minutes) +
                          " мин (" + cost.to_string() + ")");
    return cost;
}

std::shared_ptr<Booking> GameCenter::create_booking(int client_id, int resource_id, const TimeSlot& slot,
                                                    int guests, Minutes now) {
    const auto client = get_client(client_id);
    const auto resource = resources_.get(resource_id);
    require_future(slot, now);

    if (guests < 1 || guests > resource->capacity()) {
        throw InvalidInputException("Количество участников должно быть от 1 до " +
                                    std::to_string(resource->capacity()));
    }
    if (!resource->is_available()) {
        throw ResourceUnavailableException("Ресурс \"" + resource->name() + "\" на обслуживании");
    }
    validate_zone_age(client->age_on(slot.start() / kMinutesPerDay), *resource);
    check_age_validity(*client, slot);
    if (!is_resource_free(resource_id, slot)) {
        throw BookingConflictException("Ресурс \"" + resource->name() + "\" уже занят в это время");
    }

    const Money price = quote(*client, *resource, slot, guests);
    withdraw(client_id, price, "Бронь: " + resource->name(), now, "booking");
    auto booking = std::make_shared<Booking>(bookings_.next_id(), client_id, resource_id, slot, guests, price);
    bookings_.add_item(booking);
    log_activity(now, "Бронь #" + std::to_string(booking->id()) + ": " + client->login() + " - " +
                          resource->name() + ", " + timeutil::format_datetime(slot.start()) + " (" +
                          price.to_string() + ")");
    return booking;
}

std::shared_ptr<Booking> GameCenter::update_booking(int booking_id, int requester_id, const TimeSlot& slot,
                                                    int guests, Minutes now) {
    const auto booking = bookings_.get(booking_id);
    if (requester_id >= 0 && booking->client_id() != requester_id) {
        throw AccessDeniedException("Нельзя изменить чужую бронь");
    }
    if (std::dynamic_pointer_cast<EventBooking>(booking)) {
        throw InvalidInputException("Мероприятие нельзя изменить: отмените его и создайте заново");
    }
    if (booking->slot().start() <= now) {
        throw InvalidInputException("Бронь уже началась, изменение невозможно");
    }
    require_future(slot, now);

    const auto client = get_client(booking->client_id());
    const auto resource = resources_.get(booking->resource_id());
    if (guests < 1 || guests > resource->capacity()) {
        throw InvalidInputException("Количество участников должно быть от 1 до " +
                                    std::to_string(resource->capacity()));
    }
    validate_zone_age(client->age_on(slot.start() / kMinutesPerDay), *resource);
    check_age_validity(*client, slot);
    if (!is_resource_free(resource->id(), slot, booking_id)) {
        throw BookingConflictException("Ресурс \"" + resource->name() + "\" уже занят в это время");
    }

    const Money new_price = quote(*client, *resource, slot, guests);
    const Money old_price = booking->price();
    if (new_price.cents() > old_price.cents()) {
        withdraw(client->id(), new_price - old_price, "Доплата за изменение брони #" + std::to_string(booking_id),
                 now, "booking");
    } else if (new_price.cents() < old_price.cents()) {
        const Money back = old_price - new_price;
        client->add_funds(back);
        log_.record(client->id(), now, TransactionType::Refund, back,
                    "Возврат при изменении брони #" + std::to_string(booking_id));
    }
    booking->reschedule(slot, guests, new_price);
    log_activity(now, "Изменена бронь #" + std::to_string(booking_id) + ": " + resource->name() + ", " +
                          timeutil::format_datetime(slot.start()) + " (" + new_price.to_string() + ")");
    return booking;
}

Minutes GameCenter::earliest_free_start(int resource_id, Minutes from, int duration) const {
    constexpr Minutes kStep = 15;
    const Minutes first = (from + kStep - 1) / kStep * kStep;
    for (Minutes start = first; start < first + 2 * kMinutesPerDay; start += kStep) {
        if (is_resource_free(resource_id, TimeSlot(start, duration))) {
            return start;
        }
    }
    return -1;
}

std::vector<Alternative> GameCenter::suggest_alternatives(int client_id, int resource_id, const TimeSlot& slot,
                                                          int guests, std::size_t limit) const {
    std::vector<Alternative> result;
    const auto client = get_client(client_id);
    const auto original = resources_.find(resource_id);
    // Ночью несовершеннолетним нельзя ничего - рекомендовать нечего.
    if (client->age_on(slot.start() / kMinutesPerDay) < kAdultAge && slot.touches_night()) {
        return result;
    }

    // 1) То же время на другом ресурсе: сначала того же вида, затем остальные, дешевле - раньше.
    std::vector<std::pair<std::pair<int, long long>, std::shared_ptr<Resource>>> candidates;
    for (const auto& resource : resources_.values()) {
        if (resource->id() == resource_id || !resource->is_available() || guests > resource->capacity() ||
            !resource->allows_age(client->age_on(slot.start() / kMinutesPerDay)) ||
            !is_resource_free(resource->id(), slot)) {
            continue;
        }
        const Money price = quote(*client, *resource, slot, guests);
        if (price.cents() > client->balance().cents()) {
            continue;
        }
        const int same_kind = (original && resource->kind() == original->kind()) ? 0 : 1;
        candidates.push_back({{same_kind, price.cents()}, resource});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    // 2) Ближайшее свободное время на исходном ресурсе - первой рекомендацией.
    if (original && original->is_available() && guests <= original->capacity()) {
        const Minutes next = earliest_free_start(resource_id, slot.start(), slot.duration());
        if (next >= 0 && next != slot.start()) {
            const TimeSlot moved(next, slot.duration());
            const bool night_ok = client->age_on(next / kMinutesPerDay) >= kAdultAge || !moved.touches_night();
            if (night_ok && quote(*client, *original, moved, guests).cents() <= client->balance().cents()) {
                result.push_back({resource_id, next, "то же место, ближайшее свободное время"});
            }
        }
    }
    for (const auto& candidate : candidates) {
        if (result.size() >= limit) {
            break;
        }
        const bool same = candidate.first.first == 0;
        result.push_back({candidate.second->id(), slot.start(),
                          same ? "тот же вид, в желаемое время" : "другой вид, в желаемое время"});
    }
    return result;
}

Money GameCenter::refund_amount(int booking_id, Minutes now) const {
    const auto booking = bookings_.get(booking_id);
    const Minutes minutes_left = booking->slot().start() - now;
    double refund_share = 0.0;
    if (minutes_left >= 24 * 60) {
        refund_share = 1.0;
    } else if (minutes_left >= 2 * 60) {
        refund_share = 0.5;
    }
    return booking->price() * refund_share;
}

Money GameCenter::cancel_booking(int booking_id, int requester_id, Minutes now) {
    const auto booking = bookings_.get(booking_id);
    if (requester_id >= 0 && booking->client_id() != requester_id) {
        throw AccessDeniedException("Нельзя отменить чужую бронь");
    }
    const Minutes minutes_left = booking->slot().start() - now;
    if (minutes_left <= 0) {
        throw InvalidInputException("Бронь уже началась, отмена невозможна");
    }

    const Money refund = refund_amount(booking_id, now);
    if (refund.cents() > 0) {
        get_client(booking->client_id())->add_funds(refund);
        log_.record(booking->client_id(), now, TransactionType::Refund, refund,
                    "Возврат за отмену брони #" + std::to_string(booking_id));
    }
    log_activity(now, "Отмена брони #" + std::to_string(booking_id) + ", возврат " + refund.to_string());
    bookings_.remove_item(booking_id);
    return refund;
}

EventTimeline GameCenter::generate_event_timeline(const EventRequest& request) const {
    return EventPlanner(*this).generate_event_timeline(request);
}

std::shared_ptr<EventBooking> GameCenter::create_event_booking(int client_id, const std::string& event_name,
                                                               const EventTimeline& timeline, int guests,
                                                               int avg_age, Minutes now) {
    const auto client = get_client(client_id);
    if (timeline.empty()) {
        throw InvalidInputException("Таймлайн мероприятия пуст");
    }
    const TimeSlot span = timeline.span();
    require_future(span, now);
    if (client->age_on(span.start() / kMinutesPerDay) < kAdultAge) {
        throw AgeValidationException("Организатор мероприятия должен быть совершеннолетним");
    }
    check_age_validity(*client, span);

    for (const TimelineItem& item : timeline.items) {
        for (const int id : item.resource_ids) {
            validate_zone_age(avg_age, *resources_.get(id));
        }
    }
    const auto conflicts = EventPlanner(*this).check_timeline_intersections(timeline);
    if (!conflicts.empty()) {
        throw BookingConflictException("Конфликт расписания: " + conflicts.front());
    }

    withdraw(client_id, timeline.total, "Мероприятие: " + event_name, now, "event");
    auto booking = std::make_shared<EventBooking>(bookings_.next_id(), client_id, event_name, guests, timeline);
    bookings_.add_item(booking);
    log_activity(now, "Мероприятие #" + std::to_string(booking->id()) + " \"" + booking->event_name() + "\": " +
                          client->login() + ", " + timeutil::format_datetime(span.start()) + " (" +
                          timeline.total.to_string() + ")");
    return booking;
}

// ------------------------------------------------------------------ Журнал

void GameCenter::log_activity(Minutes now, const std::string& text) {
    activity_.push_back("[" + timeutil::format_datetime(now) + "] " + text);
    if (activity_.size() > kMaxActivityLines) {
        activity_.erase(activity_.begin(), activity_.begin() + static_cast<std::ptrdiff_t>(activity_.size() - kMaxActivityLines));
    }
}

// ------------------------------------------------------------------ Хранение

void GameCenter::save_all(const std::string& directory) const {
    std::filesystem::create_directories(directory);
    users_.save_to_file(file_path(directory, "users.txt"));
    resources_.save_to_file(file_path(directory, "resources.txt"));
    bookings_.save_to_file(file_path(directory, "bookings.txt"));
    products_.save_to_file(file_path(directory, "products.txt"));
    orders_.save_to_file(file_path(directory, "orders.txt"));
    log_.entries().save_to_file(file_path(directory, "transactions.txt"));

    std::ofstream activity(file_path(directory, "activity.log"), std::ios::trunc);
    if (!activity) {
        throw FileFormatException("Не удалось записать activity.log");
    }
    for (const std::string& line : activity_) {
        activity << line << '\n';
    }
}

bool GameCenter::load_all(const std::string& directory) {
    if (!users_.load_from_file(file_path(directory, "users.txt"), make_user)) {
        return false;
    }
    resources_.load_from_file(file_path(directory, "resources.txt"), make_resource);
    bookings_.load_from_file(file_path(directory, "bookings.txt"), make_booking);
    log_.entries().load_from_file(file_path(directory, "transactions.txt"), make_transaction);
    const bool had_shop = products_.load_from_file(file_path(directory, "products.txt"), make_product);
    orders_.load_from_file(file_path(directory, "orders.txt"), make_order);

    activity_.clear();
    std::ifstream activity(file_path(directory, "activity.log"));
    std::string line;
    while (std::getline(activity, line)) {
        if (!line.empty()) {
            activity_.push_back(line);
        }
    }

    // Данные из старой версии: добавляем новые зоны и товары один раз.
    if (!had_shop) {
        seed_extra_resources();
        seed_default_products();
        save_all(directory);
    }
    return true;
}

void GameCenter::seed_extra_resources() {
    for (int i = 1; i <= 2; ++i) {
        add_resource(std::make_shared<VRZone>(resources_.next_id(), "VR-арена " + std::to_string(i),
                                              Money::from_double(15), 12, 60, 4, 4));
    }
    for (int i = 1; i <= 3; ++i) {
        add_resource(std::make_shared<ConsoleZone>(resources_.next_id(), "PS5-0" + std::to_string(i),
                                                   Money::from_double(8), 4, "PlayStation 5"));
    }
    for (int i = 1; i <= 2; ++i) {
        add_resource(std::make_shared<BilliardsTable>(resources_.next_id(), "Бильярд " + std::to_string(i),
                                                      Money::from_double(14), 4));
    }
}

void GameCenter::seed_default_products() {
    add_product("Вода 0.5 л", "Напитки", Money::from_double(1.5), 60);
    add_product("Cola 0.5 л", "Напитки", Money::from_double(2.5), 50);
    add_product("Энергетик", "Напитки", Money::from_double(3.5), 40);
    add_product("Чай / кофе", "Напитки", Money::from_double(2.0), 80);
    add_product("Пицца (кусок)", "Еда", Money::from_double(4.0), 30);
    add_product("Бургер", "Еда", Money::from_double(6.5), 25);
    add_product("Попкорн", "Еда", Money::from_double(3.0), 40);
    add_product("Чипсы", "Еда", Money::from_double(2.5), 45);
    add_product("Наушники (аренда на день)", "Аксессуары", Money::from_double(5.0), 20);
    add_product("Игровая мышь (аренда на день)", "Аксессуары", Money::from_double(4.0), 15);
    add_product("Фото на память", "Услуги", Money::from_double(5.0), 999);
}

void GameCenter::seed_demo_data(Minutes now) {
    create_staff(Role::Owner, "owner", "owner123", "Владелец Центра");
    create_staff(Role::Administrator, "admin", "admin123", "Администратор Зала");

    const auto adult = register_client("client", "client123", "Иван Петров",
                                       timeutil::parse_date_days("1999-05-15"));
    const auto kid = register_client("kid", "kid12345", "Миша Сидоров", timeutil::parse_date_days("2014-03-10"));
    deposit(adult->id(), Money::from_double(300), now);
    deposit(kid->id(), Money::from_double(100), now);

    for (int i = 1; i <= 8; ++i) {
        add_resource(std::make_shared<PCZone>(resources_.next_id(), "PC-0" + std::to_string(i),
                                              Money::from_double(6), PcTier::Standard, "Intel Core i5-12400F",
                                              "NVIDIA RTX 3060", 16));
    }
    for (int i = 1; i <= 4; ++i) {
        add_resource(std::make_shared<PCZone>(resources_.next_id(), "VIP-0" + std::to_string(i),
                                              Money::from_double(6), PcTier::Vip, "Intel Core i7-14700K",
                                              "NVIDIA RTX 4080", 32));
    }
    add_resource(std::make_shared<LaserTagArena>(resources_.next_id(), "Лазертаг-арена", Money::from_double(12),
                                                 7, 60, 20, 10));
    add_resource(std::make_shared<RopePark>(resources_.next_id(), "Верёвочный городок", Money::from_double(10),
                                            5, 65, 15, 6));
    add_resource(std::make_shared<ClimbingWall>(resources_.next_id(), "Скалодром", Money::from_double(9), 8, 65,
                                                10, 8));
    add_resource(std::make_shared<RelaxZone>(resources_.next_id(), "Зона отдыха (кафе)", Money::from_double(40),
                                             30));
    seed_extra_resources();
    seed_default_products();
    log_activity(now, "Созданы демонстрационные данные");
}

}  // namespace gc
