#pragma once

#include "KineticScroller.h"

#include <pluginsystem/IKonsolePlugin.h>

#include <QAction>

class KineticScrollPlugin : public Konsole::IKonsolePlugin
{
    Q_OBJECT

public:
    KineticScrollPlugin(QObject *parent, const QVariantList &args);
    ~KineticScrollPlugin() override;

    void createWidgetsForMainWindow(Konsole::MainWindow *mainWindow) override;
    void activeViewChanged(Konsole::SessionController *controller, Konsole::MainWindow *mainWindow) override;
    QList<QAction *> menuBarActions(Konsole::MainWindow *mainWindow) const override;

    static bool isEnabled();
    void setEnabled(bool enabled);

    const KineticScroller *scroller() const
    {
        return &m_scroller;
    }

Q_SIGNALS:
    void enabledChanged(bool enabled);

private:
    KineticScroller m_scroller;
};
