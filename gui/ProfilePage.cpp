#include "ProfilePage.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

#include "Analytics.h"
#include "BookingActions.h"
#include "ChartWidget.h"
#include "Dialogs.h"
#include "Exceptions.h"
#include "GuiUtils.h"
#include "Icons.h"
#include "Report.h"
#include "Theme.h"
#include "TimeUtils.h"
#include "TimelineView.h"


ProfilePage::ProfilePage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void ProfilePage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    layout->addWidget(make_section_title("Программа лояльности", page));
    profile_progress_ = new QProgressBar(page);
    profile_progress_->setRange(0, 100);
    layout->addWidget(profile_progress_);
    profile_next_ = new QLabel(page);
    profile_next_->setObjectName("muted");
    layout->addWidget(profile_next_);

    layout->addWidget(make_section_title("Мои операции", page));
    history_table_ = make_table(page, {"Время", "Тип", "Категория", "Сумма", "Описание"});
    layout->addWidget(history_table_, 1);
}

void ProfilePage::refresh() {
    const gc::LoyaltyLevel level = center_.loyalty_level(user_->id());
    if (level.next_threshold.cents() > 0) {
        const double percent = 100.0 * static_cast<double>(level.spent.cents()) /
                               static_cast<double>(level.next_threshold.cents());
        profile_progress_->setValue(std::min(100, static_cast<int>(percent)));
        profile_progress_->setFormat(qs(level.name) + " · скидка " + QString::number(level.discount_percent) + "%  (%p%)");
        profile_next_->setText("Потрачено " + money_text(level.spent) + " из " + money_text(level.next_threshold) +
                               " до уровня «" + qs(level.next_name) + "»");
    } else {
        profile_progress_->setValue(100);
        profile_progress_->setFormat(qs(level.name) + " · скидка " + QString::number(level.discount_percent) + "% (максимум)");
        profile_next_->setText("Потрачено " + money_text(level.spent) + ". Вы достигли максимального уровня!");
    }

    std::vector<std::shared_ptr<gc::Transaction>> mine;
    for (const auto& entry : center_.transactions().entries().values()) {
        if (entry->client_id() == user_->id()) {
            mine.push_back(entry);
        }
    }
    std::reverse(mine.begin(), mine.end());
    history_table_->setRowCount(static_cast<int>(mine.size()));
    for (std::size_t i = 0; i < mine.size(); ++i) {
        const int row = static_cast<int>(i);
        set_cell(history_table_, row, 0, qs(gc::timeutil::format_datetime(mine[i]->timestamp())));
        set_cell(history_table_, row, 1, qs(gc::to_string(mine[i]->type())));
        set_cell(history_table_, row, 2, qs(mine[i]->category()));
        set_cell(history_table_, row, 3, money_text(mine[i]->amount()));
        set_cell(history_table_, row, 4, qs(mine[i]->description()));
    }
}
