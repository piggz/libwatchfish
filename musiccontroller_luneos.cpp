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

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonParseError>
#include <QtCore/QLoggingCategory>

#include <glib.h>

#include "musiccontroller.h"
#include "musiccontroller_luneos_p.h"

namespace watchfish
{

Q_LOGGING_CATEGORY(musicControllerCat, "watchfish-MusicController")

MusicControllerPrivate::MusicControllerPrivate(MusicController *q)
	: QObject(q), q_ptr(q)
{
	start();
}

MusicControllerPrivate::~MusicControllerPrivate()
{
	if (_handle) {
		LSError lserror;
		LSErrorInit(&lserror);
		if (!LSUnregister(_handle, &lserror)) {
			qCWarning(musicControllerCat) << "LSUnregister failed:" << lserror.message;
			LSErrorFree(&lserror);
		}
		_handle = nullptr;
	}
}

void MusicControllerPrivate::start()
{
	LSError lserror;
	LSErrorInit(&lserror);

	if (!LSRegister("uk.co.piggz.amazfish.music", &_handle, &lserror)) {
		qCWarning(musicControllerCat) << "Could not register on the luna bus:" << lserror.message;
		LSErrorFree(&lserror);
		_handle = nullptr;
		return;
	}

	if (!LSGmainContextAttach(_handle, g_main_context_default(), &lserror)) {
		qCWarning(musicControllerCat) << "Could not attach to the main loop:" << lserror.message;
		LSErrorFree(&lserror);
		LSUnregister(_handle, &lserror);
		_handle = nullptr;
		return;
	}

	// receiveMediaPlaybackInfo with no eventType delivers playStatus and
	// mediaMetaData for the active session on display 0, and again on change.
	if (!LSCall(_handle,
				"luna://com.webos.service.mediacontroller/receiveMediaPlaybackInfo",
				"{\"displayId\":0,\"subscribe\":true}",
				&MusicControllerPrivate::playbackCallback, this,
				&_token, &lserror)) {
		qCWarning(musicControllerCat) << "Could not subscribe to playback info:" << lserror.message;
		LSErrorFree(&lserror);
	}
}

bool MusicControllerPrivate::playbackCallback(LSHandle *sh, LSMessage *reply, void *ctx)
{
	Q_UNUSED(sh);
	MusicControllerPrivate *self = static_cast<MusicControllerPrivate *>(ctx);
	if (const char *payload = LSMessageGetPayload(reply)) {
		self->handlePlaybackInfo(QByteArray(payload));
	}
	return true;
}

void MusicControllerPrivate::handlePlaybackInfo(const QByteArray &payload)
{
	Q_Q(MusicController);

	QJsonParseError perr;
	const QJsonDocument doc = QJsonDocument::fromJson(payload, &perr);
	if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
		qCWarning(musicControllerCat) << "Could not parse playback payload:" << perr.errorString();
		return;
	}
	const QJsonObject obj = doc.object();

	// playStatus is one of the PLAYSTATE_* strings; map to our status enum.
	if (obj.contains("playStatus")) {
		const QString playStatus = obj.value("playStatus").toString();
		MusicController::Status status = MusicController::StatusNoPlayer;
		if (playStatus == QLatin1String("PLAYSTATE_PLAYING")) {
			status = MusicController::StatusPlaying;
		} else if (playStatus == QLatin1String("PLAYSTATE_PAUSED")) {
			status = MusicController::StatusPaused;
		} else if (playStatus == QLatin1String("PLAYSTATE_STOPPED")) {
			status = MusicController::StatusStopped;
		}
		if (status != _status) {
			_status = status;
			emit q->statusChanged();
		}
	}

	// mediaMetaData carries title/artist/album (+ totalDuration/genre we ignore).
	if (obj.contains("mediaMetaData") && obj.value("mediaMetaData").isObject()) {
		const QJsonObject meta = obj.value("mediaMetaData").toObject();

		const QString title = meta.value("title").toString();
		if (title != _title) {
			_title = title;
			emit q->titleChanged();
		}
		const QString artist = meta.value("artist").toString();
		if (artist != _artist) {
			_artist = artist;
			emit q->artistChanged();
		}
		const QString album = meta.value("album").toString();
		if (album != _album) {
			_album = album;
			emit q->albumChanged();
		}
		emit q->metadataChanged();
	}
}

void MusicControllerPrivate::sendKey(const char *keyEvent)
{
	if (!_handle) {
		return;
	}

	LSError lserror;
	LSErrorInit(&lserror);

	const QByteArray payload =
			QByteArray("{\"displayId\":0,\"keyEvent\":\"") + keyEvent + "\"}";

	if (!LSCallOneReply(_handle,
						"luna://com.webos.service.mediacontroller/injectMediaKeyEvent",
						payload.constData(),
						nullptr, nullptr, nullptr, &lserror)) {
		qCWarning(musicControllerCat) << "injectMediaKeyEvent failed:" << lserror.message;
		LSErrorFree(&lserror);
	}
}

MusicController::MusicController(QObject *parent) :
	QObject(parent), d_ptr(new MusicControllerPrivate(this))
{
}

MusicController::~MusicController()
{
	delete d_ptr;
}

MusicController::Status MusicController::status() const
{
	Q_D(const MusicController);
	return d->_status;
}

QString MusicController::service() const
{
	Q_D(const MusicController);
	return d->_status == StatusNoPlayer
			? QString()
			: QStringLiteral("com.webos.service.mediacontroller");
}

QString MusicController::title() const
{
	Q_D(const MusicController);
	return d->_title;
}

QString MusicController::album() const
{
	Q_D(const MusicController);
	return d->_album;
}

QString MusicController::artist() const
{
	Q_D(const MusicController);
	return d->_artist;
}

QString MusicController::albumArt() const
{
	// Cover art is available via getMediaCoverArtPath; not forwarded yet.
	return QString();
}

int MusicController::duration() const
{
	return 0;
}

MusicController::RepeatStatus MusicController::repeat() const
{
	return RepeatNone;
}

bool MusicController::shuffle() const
{
	return false;
}

int MusicController::volume() const
{
	// System volume is owned by the audio service, not mediacontroller.
	return 0;
}

void MusicController::play()
{
	Q_D(MusicController);
	d->sendKey("play");
}

void MusicController::pause()
{
	Q_D(MusicController);
	d->sendKey("pause");
}

void MusicController::playPause()
{
	Q_D(MusicController);
	d->sendKey(d->_status == StatusPlaying ? "pause" : "play");
}

void MusicController::next()
{
	// com.webos.service.mediacontroller has no next/previous key event.
	qCDebug(musicControllerCat) << "next() not supported on LuneOS mediacontroller";
}

void MusicController::previous()
{
	qCDebug(musicControllerCat) << "previous() not supported on LuneOS mediacontroller";
}

void MusicController::setVolume(const uint newVolume)
{
	Q_UNUSED(newVolume);
}

void MusicController::volumeUp()
{
}

void MusicController::volumeDown()
{
}

}
