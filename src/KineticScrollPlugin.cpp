#include "KineticScrollPlugin.h"

#include <MainWindow.h>

#include <KActionCollection>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KPluginFactory>
#include <KSharedConfig>

K_PLUGIN_CLASS_WITH_JSON(KineticScrollPlugin, "konsole_kineticscrollplugin.json")

namespace
{
const QString ActionName = QStringLiteral("kinetic-scrolling");

KConfigGroup config()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("KineticScrollPlugin"));
}
}

KineticScrollPlugin::KineticScrollPlugin(QObject *parent, const QVariantList &args)
    : Konsole::IKonsolePlugin(parent, args)
{
    setName(QStringLiteral("KineticScroll"));
    m_scroller.setTimeConstant(qBound(50, config().readEntry("TimeConstant", 325), 2000));
    m_scroller.setEnabled(isEnabled());
}

KineticScrollPlugin::~KineticScrollPlugin() = default;

bool KineticScrollPlugin::isEnabled()
{
    return config().readEntry("Enabled", true);
}

void KineticScrollPlugin::setEnabled(bool enabled)
{
    if (enabled == isEnabled()) {
        return;
    }
    KConfigGroup group = config();
    group.writeEntry("Enabled", enabled);
    group.syncNow();
    m_scroller.setEnabled(enabled);
    Q_EMIT enabledChanged(enabled);
}

void KineticScrollPlugin::createWidgetsForMainWindow(Konsole::MainWindow *mainWindow)
{
    auto *action = new QAction(i18n("Kinetic Scrolling"), mainWindow);
    action->setCheckable(true);
    action->setChecked(isEnabled());
    mainWindow->actionCollection()->addAction(ActionName, action);
    connect(action, &QAction::toggled, this, &KineticScrollPlugin::setEnabled);
    connect(this, &KineticScrollPlugin::enabledChanged, action, &QAction::setChecked);
}

void KineticScrollPlugin::activeViewChanged(Konsole::SessionController *, Konsole::MainWindow *)
{
}

QList<QAction *> KineticScrollPlugin::menuBarActions(Konsole::MainWindow *mainWindow) const
{
    return {mainWindow->actionCollection()->action(ActionName)};
}

#include "KineticScrollPlugin.moc"
#include "moc_KineticScrollPlugin.cpp"
