#pragma once

#include "BasePage.h"

class QLineEdit;
class QPlainTextEdit;

class ActivityPage : public BasePage {
    Q_OBJECT

public:
    explicit ActivityPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Журнал действий"; }
    QString icon_tag() const override { return "LIST"; }
    void refresh() override;

private:
    void build();

    QPlainTextEdit* activity_edit_ = nullptr;
    QLineEdit* activity_filter_ = nullptr;
};
