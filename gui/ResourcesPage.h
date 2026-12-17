#pragma once

#include "BasePage.h"

class QTableWidget;

class ResourcesPage : public BasePage {
    Q_OBJECT

public:
    explicit ResourcesPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Ресурсы"; }
    QString icon_tag() const override { return "SETTINGS"; }
    void refresh() override;

private:
    void build();
    void on_add_resource();
    void on_edit_price();
    void on_toggle_maintenance();
    void on_remove_resource();

    QTableWidget* resources_table_ = nullptr;
};
