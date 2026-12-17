#pragma once

#include "BasePage.h"

class QComboBox;
class QLineEdit;
class QPushButton;
class QSpinBox;

class SettingsPage : public BasePage {
    Q_OBJECT

public:
    explicit SettingsPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Настройки"; }
    QString icon_tag() const override { return "SETTINGS"; }

signals:
    void settings_applied();  // тема, акцент или интервал обновления изменились

private:
    void build();
    void on_pick_accent();
    void on_reset_accent();
    void on_apply_settings();
    void on_open_data_folder();
    void on_backup_data();

    QComboBox* theme_combo_ = nullptr;
    QPushButton* accent_button_ = nullptr;
    QSpinBox* font_spin_ = nullptr;
    QSpinBox* refresh_spin_ = nullptr;
    QLineEdit* club_edit_ = nullptr;
    QString pending_accent_;
};
