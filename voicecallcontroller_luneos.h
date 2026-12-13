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

#ifndef WATCHFISH_VOICECALLCONTROLLER_LUNEOS_H
#define WATCHFISH_VOICECALLCONTROLLER_LUNEOS_H

#include <QtCore/QLoggingCategory>
#include <QtCore/QString>

#include "voicecallcontrollerbase.h"

class OrgNemomobileVoicecallVoiceCallManagerInterface;
class OrgNemomobileVoicecallVoiceCallInterface;

namespace watchfish
{

Q_DECLARE_LOGGING_CATEGORY(voiceCallControllerCat)

class VoiceCallController : public VoiceCallControllerBase
{
	Q_OBJECT

public:
	explicit VoiceCallController(QObject *parent = 0);
	~VoiceCallController();

	bool inCall() const override;
	bool ringing() const override;
	QString callerId() const override;

	void hangup() override;
	void silence() override;
	void answer() override;
	QString findPersonByNumber(const QString &number) override;

private slots:
	void handleActiveVoiceCallChanged();
	void handleActiveVoiceCallStatusChanged(int status, const QString &statusText);
	void handleActiveVoiceCallLineIdChanged(const QString &lineId);

private:
	void setCallStatus(int status);
	void setCallerId(const QString &callerId);

	OrgNemomobileVoicecallVoiceCallManagerInterface *m_vcm;
	OrgNemomobileVoicecallVoiceCallInterface *m_activeCall;

	bool m_inCall;
	bool m_ringing;
	QString m_callerId;
};

} // namespace

#endif // WATCHFISH_VOICECALLCONTROLLER_LUNEOS_H
