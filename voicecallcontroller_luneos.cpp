/*
 *  libwatchfish - library with common functionality for smartwatch connector programs.
 *
 *  LuneOS voice call backend: tracks the active call through the upstream
 *  nemomobile voicecall-manager (org.nemomobile.voicecall) on the session bus,
 *  the same interface the Sailfish backend uses, but without QtContacts.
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

#include "voicecallcontroller_luneos.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QString>
#include <QtDBus/QDBusConnection>

#include "lunadbquery_luneos.h"
#include "voicecall_interface.h"
#include "voicecallmanager_interface.h"

namespace watchfish
{

// voiceCallControllerCat is defined in voicecallcontrollerbase.cpp.

namespace {
// Call status values reported by nemomobile voicecall, in the same order as
// its VoiceCallHandler::VoiceCallStatus enum.
enum CallStatus {
	STATUS_NULL = 0,
	STATUS_ACTIVE,
	STATUS_HELD,
	STATUS_DIALING,
	STATUS_ALERTING,
	STATUS_INCOMING,
	STATUS_WAITING,
	STATUS_DISCONNECTED
};

// Keep only the digits of a phone number, for a forgiving comparison that
// ignores spaces, dashes, parentheses and the country-code plus.
QString digitsOnly(const QString &s)
{
	QString out;
	for (const QChar &c : s) {
		if (c.isDigit()) {
			out.append(c);
		}
	}
	return out;
}

// Two numbers match if they are equal, or (for longer numbers) one ends with
// the other, so a local number matches its international form.
bool numbersMatch(const QString &a, const QString &b)
{
	if (a.isEmpty() || b.isEmpty()) {
		return false;
	}
	if (a == b) {
		return true;
	}
	const int n = qMin(a.size(), b.size());
	if (n < 7) {
		return false;
	}
	return a.right(n) == b.right(n);
}

// Best-effort display name for a webOS contact record.
QString contactDisplayName(const QJsonObject &contact)
{
	const QString display = contact.value(QStringLiteral("displayName")).toString();
	if (!display.isEmpty()) {
		return display;
	}
	const QJsonObject name = contact.value(QStringLiteral("name")).toObject();
	const QString given = name.value(QStringLiteral("givenName")).toString();
	const QString family = name.value(QStringLiteral("familyName")).toString();
	return (given + QLatin1Char(' ') + family).trimmed();
}
}

VoiceCallController::VoiceCallController(QObject *parent)
	: VoiceCallControllerBase(parent),
	  m_vcm(new OrgNemomobileVoicecallVoiceCallManagerInterface("org.nemomobile.voicecall",
															   "/", QDBusConnection::sessionBus(), this)),
	  m_activeCall(nullptr),
	  m_inCall(false),
	  m_ringing(false)
{
	connect(m_vcm, &OrgNemomobileVoicecallVoiceCallManagerInterface::activeVoiceCallChanged,
			this, &VoiceCallController::handleActiveVoiceCallChanged);
	handleActiveVoiceCallChanged();
}

VoiceCallController::~VoiceCallController()
{
	delete m_activeCall;
}

void VoiceCallController::handleActiveVoiceCallChanged()
{
	delete m_activeCall;
	m_activeCall = nullptr;

	const QString id = m_vcm->activeVoiceCall();
	qCDebug(voiceCallControllerCat) << "Active voice call changed" << id;

	if (id.isEmpty()) {
		setCallStatus(STATUS_NULL);
		setCallerId(QString());
		return;
	}

	m_activeCall = new OrgNemomobileVoicecallVoiceCallInterface("org.nemomobile.voicecall",
															   QString("/calls/%1").arg(id),
															   m_vcm->connection(), this);
	connect(m_activeCall, &OrgNemomobileVoicecallVoiceCallInterface::statusChanged,
			this, &VoiceCallController::handleActiveVoiceCallStatusChanged);
	connect(m_activeCall, &OrgNemomobileVoicecallVoiceCallInterface::lineIdChanged,
			this, &VoiceCallController::handleActiveVoiceCallLineIdChanged);

	setCallerId(m_activeCall->lineId());
	setCallStatus(m_activeCall->status());
}

void VoiceCallController::handleActiveVoiceCallStatusChanged(int status, const QString &statusText)
{
	qCDebug(voiceCallControllerCat) << "Status changed:" << status << statusText;
	setCallStatus(status);
}

void VoiceCallController::handleActiveVoiceCallLineIdChanged(const QString &lineId)
{
	qCDebug(voiceCallControllerCat) << "LineID changed:" << lineId;
	setCallerId(lineId);
}

void VoiceCallController::setCallStatus(int status)
{
	const bool oldInCall = m_inCall;
	const bool oldRinging = m_ringing;

	switch (status) {
	case STATUS_INCOMING:
		m_inCall = true;
		m_ringing = true;
		break;
	case STATUS_ACTIVE:
	case STATUS_HELD:
	case STATUS_DIALING:
	case STATUS_ALERTING:
	case STATUS_WAITING:
		m_inCall = true;
		m_ringing = false;
		break;
	case STATUS_DISCONNECTED:
	case STATUS_NULL:
	default:
		m_inCall = false;
		m_ringing = false;
		break;
	}

	if (oldInCall != m_inCall) {
		emit inCallChanged();
	}
	if (oldRinging != m_ringing) {
		emit ringingChanged();
	}
}

void VoiceCallController::setCallerId(const QString &callerId)
{
	if (callerId != m_callerId) {
		m_callerId = callerId;
		emit callerIdChanged();
	}
}

bool VoiceCallController::inCall() const
{
	return m_inCall;
}

bool VoiceCallController::ringing() const
{
	return m_ringing;
}

QString VoiceCallController::callerId() const
{
	return m_callerId;
}

void VoiceCallController::answer()
{
	qCDebug(voiceCallControllerCat) << Q_FUNC_INFO;
	if (m_activeCall) {
		m_activeCall->asyncCall("answer");
	}
}

void VoiceCallController::hangup()
{
	qCDebug(voiceCallControllerCat) << Q_FUNC_INFO;
	if (m_activeCall) {
		m_activeCall->asyncCall("hangup");
	}
}

void VoiceCallController::silence()
{
	qCDebug(voiceCallControllerCat) << Q_FUNC_INFO;
	m_vcm->asyncCall("silenceRingtone");
}

QString VoiceCallController::findPersonByNumber(const QString &number)
{
	// LuneOS has no qtpim/QtContacts, so resolve the caller through the webOS
	// contacts in db8. com.palm.contact:1 is the base kind; the synced CardDAV
	// kind extends it. There is no phone-number index, so fetch and match here.
	// Fall back to the raw number when nothing matches.
	if (number.isEmpty()) {
		return number;
	}

	const QString wantDigits = digitsOnly(number);
	if (wantDigits.isEmpty()) {
		return number;
	}

	QJsonObject query;
	query.insert(QStringLiteral("from"), QStringLiteral("com.palm.contact:1"));
	const QJsonArray rows = luneos::dbFindAll(query, 5000, 4000);

	for (const QJsonValue &v : rows) {
		const QJsonObject contact = v.toObject();
		const QJsonArray phones = contact.value(QStringLiteral("phoneNumbers")).toArray();
		for (const QJsonValue &pv : phones) {
			const QString phone = pv.toObject().value(QStringLiteral("value")).toString();
			if (numbersMatch(digitsOnly(phone), wantDigits)) {
				const QString name = contactDisplayName(contact);
				if (!name.isEmpty()) {
					return name;
				}
			}
		}
	}

	return number;
}

} // namespace
