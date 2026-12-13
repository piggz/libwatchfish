/*
 *  libwatchfish - library with common functionality for smartwatch connector programs.
 *
 *  LuneOS notification backend: sources notifications from the webOS
 *  com.webos.notification service instead of org.freedesktop.Notifications.
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonParseError>
#include <QtCore/QLoggingCategory>

#include <glib.h>

#include "notification.h"
#include "notificationmonitor.h"
#include "notificationmonitor_luneos_p.h"

namespace watchfish
{

Q_LOGGING_CATEGORY(notificationMonitorCat, "watchfish-NotificationMonitor")

NotificationMonitorPrivate::NotificationMonitorPrivate(NotificationMonitor *q)
	: QObject(q), q_ptr(q)
{
	start();
}

NotificationMonitorPrivate::~NotificationMonitorPrivate()
{
	if (_handle) {
		LSError lserror;
		LSErrorInit(&lserror);
		if (!LSUnregister(_handle, &lserror)) {
			qCWarning(notificationMonitorCat) << "LSUnregister failed:" << lserror.message;
			LSErrorFree(&lserror);
		}
		_handle = nullptr;
	}
}

void NotificationMonitorPrivate::start()
{
	LSError lserror;
	LSErrorInit(&lserror);

	if (!LSRegister("uk.co.piggz.amazfish", &_handle, &lserror)) {
		qCWarning(notificationMonitorCat) << "Could not register on the luna bus:" << lserror.message;
		LSErrorFree(&lserror);
		_handle = nullptr;
		return;
	}

	// Qt uses the glib event dispatcher on Linux, so attaching luna-service2 to
	// the default glib context lets replies arrive on the Qt event loop.
	if (!LSGmainContextAttach(_handle, g_main_context_default(), &lserror)) {
		qCWarning(notificationMonitorCat) << "Could not attach to the main loop:" << lserror.message;
		LSErrorFree(&lserror);
		LSUnregister(_handle, &lserror);
		_handle = nullptr;
		return;
	}

	if (!LSCall(_handle,
				"luna://com.webos.notification/getToastNotification",
				"{\"subscribe\":true}",
				&NotificationMonitorPrivate::toastCallback, this,
				&_toastToken, &lserror)) {
		qCWarning(notificationMonitorCat) << "Could not subscribe to toast notifications:" << lserror.message;
		LSErrorFree(&lserror);
	}
}

bool NotificationMonitorPrivate::toastCallback(LSHandle *sh, LSMessage *reply, void *ctx)
{
	Q_UNUSED(sh);
	NotificationMonitorPrivate *self = static_cast<NotificationMonitorPrivate *>(ctx);
	if (const char *payload = LSMessageGetPayload(reply)) {
		self->handleToast(QByteArray(payload));
	}
	return true;
}

void NotificationMonitorPrivate::handleToast(const QByteArray &payload)
{
	Q_Q(NotificationMonitor);

	QJsonParseError perr;
	const QJsonDocument doc = QJsonDocument::fromJson(payload, &perr);
	if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
		qCWarning(notificationMonitorCat) << "Could not parse toast payload:" << perr.errorString();
		return;
	}
	const QJsonObject obj = doc.object();

	// A toast may arrive at the top level or nested under "toastInfo".
	const QJsonObject toast = (obj.contains("toastInfo") && obj.value("toastInfo").isObject())
			? obj.value("toastInfo").toObject() : obj;

	const QString sourceId = toast.value("sourceId").toString();
	const QString title    = toast.value("title").toString();
	const QString message  = toast.value("message").toString();
	const QString iconUrl  = toast.value("iconUrl").toString();
	const QString iconPath = toast.value("iconPath").toString();

	// The subscription ack and non-toast replies carry neither; ignore them.
	if (message.isEmpty() && title.isEmpty()) {
		qCDebug(notificationMonitorCat) << "Ignoring non-toast reply";
		return;
	}

	const uint id = _nextId++;
	Notification *n = new Notification(id, q);
	n->setAppId(sourceId);
	n->setAppName(sourceId);
	n->setSummary(title.isEmpty() ? sourceId : title);
	n->setBody(message);
	// iconPath is a local file; fall back to the (possibly remote) iconUrl.
	n->setIcon(iconPath.isEmpty() ? iconUrl : iconPath);
	n->setPreviewSummary(title.isEmpty() ? sourceId : title);
	n->setPreviewBody(message);
	n->setTransient(true);

	// webOS delivers the timestamp as milliseconds since the epoch, in a string.
	bool tsOk = false;
	const qlonglong ts = toast.value("timestamp").toString().toLongLong(&tsOk);
	if (tsOk && ts > 0) {
		n->setTimestamp(QDateTime::fromMSecsSinceEpoch(ts));
	} else {
		n->setTimestamp(QDateTime::currentDateTime());
	}

	_notifs.insert(id, n);
	emit q->notification(n);
}

NotificationMonitor::NotificationMonitor(QObject *parent) :
	QObject(parent), d_ptr(new NotificationMonitorPrivate(this))
{
}

NotificationMonitor::~NotificationMonitor()
{
	delete d_ptr;
}

Notification *NotificationMonitor::getNotification(uint id) const
{
	Q_D(const NotificationMonitor);
	return d->_notifs.value(id, nullptr);
}

}
