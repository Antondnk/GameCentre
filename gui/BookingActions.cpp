#include "BookingActions.h"

#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>

#include <memory>
#include <vector>

#include "Dialogs.h"
#include "Exceptions.h"
#include "GuiUtils.h"
#include "Icons.h"
#include "Theme.h"
#include "TimeUtils.h"

namespace {

int selected_row_id(QTableWidget* table) {
    const int row = table->currentRow();
    if (row < 0 || table->item(row, 0) == nullptr) {
        return -1;
    }
    return table->item(row, 0)->text().toInt();
}

}  // namespace

void BookingActions::book_clicked(int preselected_resource_id) {
    ctx_.run_guarded(parent_, [this, preselected_resource_id] {
        BookingDialog dialog(ctx_.center, preselected_resource_id, parent_);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        book_resource(dialog.resource_id(), dialog.start(), dialog.minutes(), dialog.guests());
    });
}

void BookingActions::book_resource(int resource_id, gc::Minutes start, int minutes, int guests) {
    const gc::TimeSlot slot(start, minutes);
    try {
        const auto booking = ctx_.center.create_booking(ctx_.user->id(), resource_id, slot, guests, gc::timeutil::now_minutes());
        ctx_.commit(parent_);
        ctx_.refresh_all();
        QMessageBox::information(parent_, "Бронь создана",
                                 "Бронь №" + QString::number(booking->id()) + ", списано: " +
                                     money_text(booking->price()));
    } catch (const gc::GameCenterException& error) {
        offer_alternatives(qs(error.what()), resource_id, slot, guests,
                           [this, minutes, guests](const gc::Alternative& choice) {
                               book_resource(choice.resource_id, choice.start, minutes, guests);
                           });
    }
}

void BookingActions::start_session_on(int resource_id, int minutes, int guests) {
    const gc::Minutes now = gc::timeutil::now_minutes();
    try {
        const gc::Money cost = ctx_.center.start_session(ctx_.user->id(), resource_id, minutes, guests, now);
        ctx_.commit(parent_);
        ctx_.refresh_all();
        QMessageBox::information(parent_, "Сеанс начат", "Списано: " + money_text(cost));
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
void BookingActions::offer_alternatives(const QString& error, int resource_id, const gc::TimeSlot& slot, int guests,
                                    const std::function<void(const gc::Alternative&)>& apply) {
    std::vector<gc::Alternative> options;
    try {
        options = ctx_.center.suggest_alternatives(ctx_.user->id(), resource_id, slot, guests);
    } catch (const gc::GameCenterException&) {
        options.clear();
    }
    if (options.empty()) {
        QMessageBox::warning(parent_, "Ошибка", error + "\n\nПодходящих вариантов на это время не найдено.");
        return;
    }

    const auto client = ctx_.center.get_client(ctx_.user->id());
    QStringList lines;
    for (const gc::Alternative& option : options) {
        const auto resource = ctx_.center.resources().get(option.resource_id);
        const gc::Money price = ctx_.center.quote(*client, *resource, gc::TimeSlot(option.start, slot.duration()), guests);
        lines << qs(resource->name()) + " (" + qs(resource->kind()) + ")  ·  " +
                     qs(gc::timeutil::format_datetime(option.start)) + "  ·  " + money_text(price) + "  ·  " +
                     qs(option.note);
    }
    AlternativesDialog dialog(error, lines, parent_);
    if (dialog.exec() != QDialog::Accepted || dialog.chosen() < 0) {
        return;
    }
    ctx_.run_guarded(parent_, [&] { apply(options[static_cast<std::size_t>(dialog.chosen())]); });
}

void BookingActions::cancel_selected(QTableWidget* table) {
    const int id = selected_row_id(table);
    if (id < 0) {
        QMessageBox::information(parent_, "Отмена брони", "Выберите бронь в таблице.");
        return;
    }
    ctx_.run_guarded(parent_, [this, id] { cancel_booking_by_id(id); });
}

void BookingActions::edit_selected(QTableWidget* table) {
    const int id = selected_row_id(table);
    if (id < 0) {
        QMessageBox::information(parent_, "Изменение брони", "Выберите бронь в таблице.");
        return;
    }
    ctx_.run_guarded(parent_, [this, id] { edit_booking_by_id(id); });
}

void BookingActions::cancel_booking_by_id(int booking_id) {
    const gc::Minutes now = gc::timeutil::now_minutes();
    const auto booking = ctx_.center.bookings().get(booking_id);
    if (booking->slot().start() <= now) {
        throw gc::InvalidInputException("Бронь уже началась, отмена невозможна");
    }
    const gc::Money refund = ctx_.center.refund_amount(booking_id, now);
    const QString question = "Отменить бронь №" + QString::number(booking_id) + "?\nВозврат: " + money_text(refund) +
                             " из " + money_text(booking->price()) +
                             "\n(≥ 24 ч до начала — 100 %, ≥ 2 ч — 50 %, позже — без возврата)";
    if (QMessageBox::question(parent_, "Отмена брони", question) != QMessageBox::Yes) {
        return;
    }
    const gc::Money paid_back = ctx_.center.cancel_booking(booking_id, ctx_.is_client() ? ctx_.user->id() : -1, now);
    ctx_.note("Отменена бронь #" + QString::number(booking_id));
    ctx_.commit(parent_);
    ctx_.refresh_all();
    QMessageBox::information(parent_, "Бронь отменена", "Возврат: " + money_text(paid_back));
}

void BookingActions::edit_booking_by_id(int booking_id) {
    const gc::Minutes now = gc::timeutil::now_minutes();
    const auto booking = ctx_.center.bookings().get(booking_id);
    if (ctx_.is_client() && booking->client_id() != ctx_.user->id()) {
        throw gc::AccessDeniedException("Нельзя изменить чужую бронь");
    }
    if (std::dynamic_pointer_cast<gc::EventBooking>(booking)) {
        throw gc::InvalidInputException("Мероприятие нельзя изменить: отмените его и создайте заново");
    }
    if (booking->slot().start() <= now) {
        throw gc::InvalidInputException("Бронь уже началась, изменение невозможно");
    }
    BookingDialog dialog(ctx_.center, booking->resource_id(), parent_, booking.get());
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const gc::Money before = booking->price();
    ctx_.center.update_booking(booking_id, ctx_.is_client() ? ctx_.user->id() : -1, gc::TimeSlot(dialog.start(), dialog.minutes()),
                           dialog.guests(), now);
    ctx_.note("Изменена бронь #" + QString::number(booking_id));
    ctx_.commit(parent_);
    ctx_.refresh_all();
    QMessageBox::information(parent_, "Бронь изменена",
                             "Новая стоимость: " + money_text(booking->price()) + " (было " + money_text(before) + ")");
}

// Щелчок по брони (на шкале или в таблице): сведения и действия.
void BookingActions::open_booking(int booking_id) {
    ctx_.run_guarded(parent_, [this, booking_id] {
        const auto booking = ctx_.center.bookings().find(booking_id);
        if (!booking) {
            return;
        }
        if (ctx_.is_client() && booking->client_id() != ctx_.user->id()) {
            QMessageBox::information(parent_, "Бронь", "Подробности чужой брони недоступны.");
            return;
        }
        const gc::Minutes now = gc::timeutil::now_minutes();
        const bool is_event = std::dynamic_pointer_cast<gc::EventBooking>(booking) != nullptr;
        const bool started = booking->slot().start() <= now;
        const auto owner = ctx_.center.users().find(booking->client_id());

        QString text = "<b>" + qs(booking->title()) + "</b> (№" + QString::number(booking->id()) + ")<br>" +
                       "Ресурсы: " + ctx_.booking_resource_names(*booking) + "<br>" +
                       "Время: " + qs(gc::timeutil::format_datetime(booking->slot().start())) + " — " +
                       qs(gc::timeutil::format_datetime(booking->slot().end())) + "<br>" +
                       "Участников: " + QString::number(booking->guests()) + "<br>" +
                       "Стоимость: " + money_text(booking->price());
        if (!ctx_.is_client() && owner) {
            text += "<br>Клиент: " + qs(owner->full_name());
        }
        if (started) {
            text += "<br><i>Бронь уже началась — изменить или отменить нельзя.</i>";
        }

        QMessageBox box(parent_);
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
