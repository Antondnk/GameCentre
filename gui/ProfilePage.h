#pragma once

#include "BasePage.h"

class QLabel;
class QProgressBar;
class QTableWidget;

class ProfilePage : public BasePage {
    Q_OBJECT

public:
    explicit ProfilePage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Мой профиль"; }
    QString icon_tag() const override { return "STAR"; }
    void refresh() override;

private:
    void build();

    QProgressBar* profile_progress_ = nullptr;
    QLabel* profile_next_ = nullptr;
    QTableWidget* history_table_ = nullptr;
};
