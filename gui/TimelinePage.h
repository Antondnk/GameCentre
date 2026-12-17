#pragma once

#include "BasePage.h"

class BookingActions;
class QDateEdit;
class QTableWidget;
class TimelineView;

class TimelinePage : public BasePage {
    Q_OBJECT

public:
    explicit TimelinePage(AppContext& ctx, BookingActions& actions, QWidget* parent = nullptr);

    QString title() const override { return "Бронирование"; }
    QString icon_tag() const override { return "CALENDAR"; }
    void refresh() override;
    void tick() override;

private:
    void build();
    void refresh_bookings();

    BookingActions& actions_;
    TimelineView* timeline_ = nullptr;
    QDateEdit* timeline_date_ = nullptr;
    QTableWidget* bookings_table_ = nullptr;
};
