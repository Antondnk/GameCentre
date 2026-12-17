#include "ActivityPage.h"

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


ActivityPage::ActivityPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void ActivityPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    activity_filter_ = new QLineEdit(page);
    activity_filter_->setPlaceholderText("Фильтр: введите часть текста (логин, ресурс, «Бронь», «Покупка»…)");
    layout->addWidget(activity_filter_);
    activity_edit_ = new QPlainTextEdit(page);
    activity_edit_->setReadOnly(true);
    activity_edit_->setFont(QFont("Consolas", 10));
    layout->addWidget(activity_edit_, 1);
    connect(activity_filter_, &QLineEdit::textChanged, this, [this](const QString&) { refresh(); });
}

void ActivityPage::refresh() {
    const QString filter = activity_filter_->text().trimmed();
    QStringList lines;
    const auto& log = center_.activity_log();
    for (auto it = log.rbegin(); it != log.rend(); ++it) {
        const QString line = qs(*it);
        if (filter.isEmpty() || line.contains(filter, Qt::CaseInsensitive)) {
            lines << line;
        }
        if (lines.size() >= 500) {
            break;
        }
    }
    activity_edit_->setPlainText(lines.join("\n"));
}
