#pragma once

#include "BasePage.h"

class QPlainTextEdit;

class ReportsPage : public BasePage {
    Q_OBJECT

public:
    explicit ReportsPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Отчёты"; }
    QString icon_tag() const override { return "REPORT"; }

private:
    void build();
    void on_report_generate();
    void on_report_save();
    void on_report_open_notepad();
    void on_report_load();

    QPlainTextEdit* report_edit_ = nullptr;
};
