/*
 * Copyright (C) 2026 LingmoOS Team.
 *
 * Author:     devalexandre <alexandre@dev2learn.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QIcon>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QSettings>
#include <QStandardPaths>

#include "mailbridge.h"
#include "calendarbridge.h"
#include "reminderservice.h"
#ifdef HAVE_LINGMO_INTENTS
#include "mailintents.h"
#endif

// The Lingmo platform theme doesn't always hand the icon theme over at startup:
// use the one set in Lingmo Settings.
static void applyIconTheme()
{
    const QString current = QIcon::themeName();
    if (!current.isEmpty() && current != QLatin1String("hicolor"))
        return;
    QSettings theme(QStringLiteral("lingmoos"), QStringLiteral("theme"));
    const bool dark = theme.value(QStringLiteral("DarkMode"), false).toBool();
    const QStringList candidates = {
        theme.value(dark ? QStringLiteral("DarkIconTheme") : QStringLiteral("IconTheme")).toString(),
        dark ? QStringLiteral("Lingmo-dark") : QStringLiteral("Lingmo"),
        dark ? QStringLiteral("Crule-dark") : QStringLiteral("Crule"),
        QStringLiteral("breeze"),
    };
    for (const QString &name : candidates) {
        if (!name.isEmpty()
            && !QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                       QStringLiteral("icons/%1/index.theme").arg(name)).isEmpty()) {
            QIcon::setThemeName(name);
            break;
        }
    }
    QIcon::setFallbackThemeName(QStringLiteral("hicolor"));
}

// A mailto: link (RFC 6068) as a draft for the composer: "mailto:ana@x.com?cc=...&subject=...&body=..."
static QVariantMap mailtoDraft(const QString &link)
{
    const QUrl url(link);
    if (url.scheme().compare(QLatin1String("mailto"), Qt::CaseInsensitive) != 0)
        return {};

    QStringList to;
    const QString path = url.path(QUrl::FullyDecoded);
    if (!path.isEmpty())
        to << path;

    QVariantMap draft;
    const QUrlQuery query(url);
    for (const auto &item : query.queryItems(QUrl::FullyDecoded)) {
        const QString key = item.first.toLower();
        if (key == QLatin1String("to"))
            to << item.second;
        else if (key == QLatin1String("cc") || key == QLatin1String("subject") || key == QLatin1String("body"))
            draft.insert(key, item.second);
    }
    draft.insert(QStringLiteral("to"), to.join(QStringLiteral(", ")));
    return draft;
}

// One window: launching Mail again (or a mailto: link) goes to the running one
class MailWindowService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.lingmo.Mail.Window")

public:
    QPointer<QQuickWindow> window;

public Q_SLOTS:
    Q_SCRIPTABLE void activate()
    {
        if (!window)
            return;
        window->show();
        window->raise();
        window->requestActivate();
    }
    Q_SCRIPTABLE void compose(const QString &link)
    {
        activate();
        const QVariantMap draft = mailtoDraft(link);
        if (window && !draft.isEmpty())
            QMetaObject::invokeMethod(window, "compose", Q_ARG(QVariant, draft));
    }
};

int main(int argc, char *argv[])
{
    // Background reminders (XDG autostart): no window, no QML
    if (ReminderService::requested(argc, argv))
        return ReminderService::runHeadless(argc, argv);
#ifdef HAVE_LINGMO_INTENTS
    // App actions for the Assistant, Flows and Spotlight (D-Bus activation): no window
    if (MailIntents::requested(argc, argv))
        return MailIntents::run(argc, argv);
#endif

    QApplication app(argc, argv);

    // Exec=lingmo-mail %u: a mailto: link from a browser or another app
    QString mailto;
    for (const QString &arg : app.arguments().mid(1)) {
        if (arg.startsWith(QLatin1String("mailto:"), Qt::CaseInsensitive))
            mailto = arg;
    }

    const QString service = QStringLiteral("com.lingmo.Mail.Window");
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(service)) {
        QDBusMessage call = QDBusMessage::createMethodCall(service, QStringLiteral("/Window"), service,
                                                           mailto.isEmpty() ? QStringLiteral("activate")
                                                                            : QStringLiteral("compose"));
        if (!mailto.isEmpty())
            call << mailto;
        if (bus.call(call, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage)
            return 0;
    }

    app.setOrganizationName(QStringLiteral("lingmoos"));
    app.setApplicationName(QStringLiteral("lingmo-mail"));
    app.setApplicationDisplayName(QObject::tr("E-mail"));
    app.setDesktopFileName(QStringLiteral("lingmo-mail"));

    applyIconTheme();
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("lingmo-mail"), QIcon(QStringLiteral(":/lingmo-mail.svg"))));

    MailBridge mail;
    qmlRegisterSingletonInstance("Lingmo.Mail", 1, 0, "Mail", &mail);
    CalendarBridge calendar;
    qmlRegisterSingletonInstance("Lingmo.Mail", 1, 0, "Calendar", &calendar);

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    mail.reloadAccounts();

    MailWindowService windowService;
    windowService.window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    bus.registerObject(QStringLiteral("/Window"), &windowService, QDBusConnection::ExportScriptableSlots);
    if (!mailto.isEmpty())
        QTimer::singleShot(0, &windowService, [&windowService, mailto] { windowService.compose(mailto); });

    return app.exec();
}

#include "main.moc"
