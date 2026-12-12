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

#ifndef WATCHFISH_NOTIFICATIONMONITOR_LUNEOS_P_H
#define WATCHFISH_NOTIFICATIONMONITOR_LUNEOS_P_H

#include <QtCore/QByteArray>
#include <QtCore/QMap>
#include <QtCore/QObject>

#include <luna-service2/lunaservice.h>

#include "notificationmonitor.h"

namespace watchfish
{

class Notification;

class NotificationMonitorPrivate : public QObject
{
	Q_OBJECT
public:
	explicit NotificationMonitorPrivate(NotificationMonitor *q);
	~NotificationMonitorPrivate();

	/** Register on the luna bus and subscribe to the toast stream. */
	void start();
	/** Turn one toast payload into a Notification and raise it. */
	void handleToast(const QByteArray &payload);

	/** luna-service2 reply callback for the getToastNotification subscription. */
	static bool toastCallback(LSHandle *sh, LSMessage *reply, void *ctx);

	NotificationMonitor * const q_ptr;
	Q_DECLARE_PUBLIC(NotificationMonitor)

	/** Current set of forwarded notifications, indexed by our own id. */
	QMap<uint, Notification *> _notifs;

	LSHandle *_handle = nullptr;
	LSMessageToken _toastToken = 0;
	/** Monotonic id handed to each forwarded notification. */
	uint _nextId = 1;
};

}

#endif // WATCHFISH_NOTIFICATIONMONITOR_LUNEOS_P_H
