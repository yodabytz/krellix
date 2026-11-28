#include "KrellthemePlugin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QRandomGenerator>
#include <QSettings>
#include <QSpinBox>
#include <QTimer>
#include <utility>

namespace {
const auto enabledKey = QStringLiteral("plugins/krelltheme/enabled");
const auto intervalKey = QStringLiteral("plugins/krelltheme/interval_minutes");
const auto shuffleKey = QStringLiteral("plugins/krelltheme/shuffle");
const auto themesKey = QStringLiteral("plugins/krelltheme/themes");
constexpr int defaultInterval = 30;
constexpr int maxInterval = 24 * 60;

int intervalMinutes(const QSettings &settings)
{
    bool ok = false;
    const int minutes = settings.value(intervalKey, defaultInterval).toInt(&ok);
    return ok ? qBound(1, minutes, maxInterval) : defaultInterval;
}

class ThemeRotation final : public KrellixBackgroundService
{
public:
    ThemeRotation(KrellixThemeActions actions, QObject *parent);
    QWidget *createSettingsPage(QWidget *parent) override;

private:
    void reschedule();
    void rotate();

    KrellixThemeActions m_actions;
    QTimer m_timer;
};

ThemeRotation::ThemeRotation(KrellixThemeActions actions, QObject *parent)
    : KrellixBackgroundService(parent)
    , m_actions(std::move(actions))
    , m_timer(this)
{
    m_timer.setObjectName(QStringLiteral("krelltheme-timer"));
    m_timer.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ThemeRotation::rotate);
    reschedule();
}

void ThemeRotation::reschedule()
{
    const QSettings settings;
    auto selected = settings.value(themesKey).toStringList();
    selected.removeDuplicates();
    if (m_actions.activate && settings.value(enabledKey, false).toBool() && selected.size() >= 2)
        m_timer.start(intervalMinutes(settings) * 60 * 1000);
    else
        m_timer.stop();
}

void ThemeRotation::rotate()
{
    if (!m_actions.activate) return;
    const QSettings settings;
    if (!settings.value(enabledKey, false).toBool()) {
        m_timer.stop();
        return;
    }

    const auto selected = settings.value(themesKey).toStringList();
    QStringList candidates;
    for (const auto &name : m_actions.available())
        if (selected.contains(name)) candidates.append(name);
    if (candidates.size() < 2) return;

    const auto current = m_actions.current();
    if (settings.value(shuffleKey, false).toBool()) {
        candidates.removeAll(current);
        for (int i = int(candidates.size()) - 1; i > 0; --i)
            candidates.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
    } else {
        const auto next = candidates.indexOf(current) + 1;
        candidates = candidates.mid(next) + candidates.mid(0, qMax(qsizetype(0), next - 1));
    }

    for (const auto &name : candidates)
        if (m_actions.activate(name)) break;
}

QWidget *ThemeRotation::createSettingsPage(QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *form = new QFormLayout(page);
    auto *enabled = new QCheckBox(tr("Rotate themes automatically"), page);
    enabled->setObjectName(QStringLiteral("krelltheme-enabled"));
    auto *interval = new QSpinBox(page);
    interval->setObjectName(QStringLiteral("krelltheme-interval"));
    interval->setRange(1, maxInterval);
    interval->setSuffix(tr(" min"));
    auto *mode = new QComboBox(page);
    mode->setObjectName(QStringLiteral("krelltheme-order"));
    mode->addItems({tr("Alphabetical"), tr("Shuffle")});
    auto *themes = new QListWidget(page);
    themes->setObjectName(QStringLiteral("krelltheme-themes"));
    themes->setMinimumHeight(96);
    themes->setAccessibleName(tr("Themes to rotate"));
    auto *status = new QLabel(page);
    status->setWordWrap(true);
    auto *note = new QLabel(tr("Changes apply to this instance only. Rotation skips changes while Settings "
                               "is open and does not overwrite your startup theme."), page);
    note->setWordWrap(true);

    const QSettings settings;
    enabled->setChecked(settings.value(enabledKey, false).toBool());
    interval->setValue(intervalMinutes(settings));
    mode->setCurrentIndex(settings.value(shuffleKey, false).toBool() ? 1 : 0);
    const auto selected = settings.value(themesKey).toStringList();
    if (m_actions.available) {
        for (const auto &name : m_actions.available()) {
            auto *row = new QListWidgetItem(name, themes);
            row->setCheckState(selected.contains(name) ? Qt::Checked : Qt::Unchecked);
        }
    }
    form->addRow(enabled);
    form->addRow(tr("Change every:"), interval);
    form->addRow(tr("Order:"), mode);
    form->addRow(tr("Include:"), themes);
    form->addRow(status);
    form->addRow(note);

    const auto checkedThemes = [themes] {
        QStringList checked;
        for (int i = 0; i < themes->count(); ++i) {
            const auto *row = themes->item(i);
            if (row->checkState() == Qt::Checked) checked.append(row->text());
        }
        return checked;
    };
    const auto updateStatus = [status, enabled, checkedThemes] {
        const auto count = checkedThemes().size();
        status->setText(!enabled->isChecked() ? ThemeRotation::tr("Rotation is off.")
            : count < 2 ? ThemeRotation::tr("Select at least two installed themes to start rotation.")
                        : ThemeRotation::tr("Rotating %n theme(s).", nullptr, int(count)));
    };
    const auto save = [service = QPointer<ThemeRotation>(this), enabled, interval, mode,
                       checkedThemes, updateStatus] {
        if (!service) return;
        QSettings saved;
        saved.setValue(enabledKey, enabled->isChecked());
        saved.setValue(intervalKey, interval->value());
        saved.setValue(shuffleKey, mode->currentIndex() == 1);
        saved.setValue(themesKey, checkedThemes());
        service->reschedule();
        updateStatus();
    };
    connect(enabled, &QCheckBox::toggled, page, save);
    connect(interval, &QSpinBox::valueChanged, page, save);
    connect(mode, &QComboBox::currentIndexChanged, page, save);
    connect(themes, &QListWidget::itemChanged, page, save);
    updateStatus();
    return page;
}
}

KrellixBackgroundService *KrellthemePlugin::createService(KrellixThemeActions actions, QObject *parent)
{
    return new ThemeRotation(std::move(actions), parent);
}
