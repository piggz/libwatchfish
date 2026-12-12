/*
 *  libwatchfish - library with common functionality for smartwatch connector programs.
 *
 *  LuneOS music backend: tracks the active media session through the webOS
 *  com.webos.service.mediacontroller service instead of MPRIS.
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

#ifndef WATCHFISH_MUSICCONTROLLER_LUNEOS_P_H
#define WATCHFISH_MUSICCONTROLLER_LUNEOS_P_H

#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QString>

#include <luna-service2/lunaservice.h>

#include "musiccontroller.h"

namespace watchfish
{

class MusicControllerPrivate : public QObject
{
	Q_OBJECT

public:
	explicit MusicControllerPrivate(MusicController *q);
	~MusicControllerPrivate();

	/** Register on the luna bus and subscribe to the active playback info. */
	void start();
	/** Apply one receiveMediaPlaybackInfo payload to the cached state. */
	void handlePlaybackInfo(const QByteArray &payload);
	/** Send a media key (play/pause) to the active session via the service. */
	void sendKey(const char *keyEvent);

	static bool playbackCallback(LSHandle *sh, LSMessage *reply, void *ctx);

	MusicController * const q_ptr;
	Q_DECLARE_PUBLIC(MusicController)

	LSHandle *_handle = nullptr;
	LSMessageToken _token = 0;

	MusicController::Status _status = MusicController::StatusNoPlayer;
	QString _title;
	QString _artist;
	QString _album;
};

}

#endif // WATCHFISH_MUSICCONTROLLER_LUNEOS_P_H
