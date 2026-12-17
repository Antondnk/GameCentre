#pragma once

#include "BasePage.h"
#include <optional>

#include "EventPlanner.h"

class QDateTimeEdit;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

class EventPage : public BasePage {
    Q_OBJECT

public:
    explicit EventPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Конструктор праздника"; }
    QString icon_tag() const override { return "GIFT"; }

private:
    void build();
    void on_generate_event_clicked();
    void on_book_event_clicked();

    QSpinBox* guests_spin_ = nullptr;
    QSpinBox* age_spin_ = nullptr;
    QDoubleSpinBox* budget_spin_ = nullptr;
    QDateTimeEdit* start_edit_ = nullptr;
    QSpinBox* stages_spin_ = nullptr;
    QTableWidget* timeline_table_ = nullptr;
    QLabel* timeline_summary_ = nullptr;
    QPushButton* book_event_button_ = nullptr;
    std::optional<gc::EventTimeline> generated_timeline_;
    gc::EventRequest generated_request_;
};
