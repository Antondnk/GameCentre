#pragma once

#include <QString>

#include <functional>

#include "AppContext.h"

class QWidget;
class QTableWidget;

// Действия с бронированиями и сеансами, общие для карты зала и шкалы броней:
// создание, изменение, отмена, подсказки альтернатив при отказе.
class BookingActions {
public:
    BookingActions(AppContext& ctx, QWidget* parent) : ctx_(ctx), parent_(parent) {}

    void book_clicked(int preselected_resource_id);        // диалог новой брони
    void start_session_on(int resource_id, int minutes, int guests);
    void open_booking(int booking_id);                     // сведения о брони и действия над ней
    void cancel_selected(QTableWidget* table);
    void edit_selected(QTableWidget* table);

private:
    // Бронирование с подсказками: при отказе предлагает другие ресурсы или время.
    void book_resource(int resource_id, gc::Minutes start, int minutes, int guests);
    void offer_alternatives(const QString& error, int resource_id, const gc::TimeSlot& slot, int guests,
                            const std::function<void(const gc::Alternative&)>& apply);
    void cancel_booking_by_id(int booking_id);
    void edit_booking_by_id(int booking_id);

    AppContext& ctx_;
    QWidget* parent_;
};
