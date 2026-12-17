#pragma once

#include "BasePage.h"
#include <map>

class QPushButton;
class QScrollArea;
class BookingActions;

class HallMapPage : public BasePage {
    Q_OBJECT

public:
    explicit HallMapPage(AppContext& ctx, BookingActions& actions, QWidget* parent = nullptr);

    QString title() const override { return "Карта зала"; }
    QString icon_tag() const override { return "MAP"; }
    void refresh() override;
    void tick() override;
    void invalidate_cache() { zone_state_cache_.clear(); }  // перекрасить кнопки зон
    void rebuild_zones();

private:
    void build();
    void on_zone_clicked(int resource_id);

    BookingActions& actions_;
    QScrollArea* map_scroll_ = nullptr;
    std::map<int, QPushButton*> zone_buttons_;
    std::map<int, QString> zone_state_cache_;
};
