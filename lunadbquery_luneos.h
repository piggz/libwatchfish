/*
 *  libwatchfish - library with common functionality for smartwatch connector programs.
 *
 *  LuneOS helper: run a synchronous webOS db8 (com.webos.service.db) find.
 *  The watchfish calendar and voice call APIs are synchronous, but luna-service2
 *  replies are delivered through a glib main loop, so each query registers a
 *  short-lived handle on its own GMainContext and spins a nested loop, bounded
 *  by a timeout, until the reply arrives.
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

#ifndef WATCHFISH_LUNADBQUERY_LUNEOS_H
#define WATCHFISH_LUNADBQUERY_LUNEOS_H

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>

#include <glib.h>
#include <luna-service2/lunaservice.h>

namespace watchfish
{
namespace luneos
{

Q_DECLARE_LOGGING_CATEGORY(lunaDbQueryCat)

namespace detail
{

struct DbCallCtx {
	GMainLoop *loop;
	QByteArray payload;
	bool gotReply;
};

inline bool dbReplyCallback(LSHandle *sh, LSMessage *reply, void *ctx)
{
	Q_UNUSED(sh);
	DbCallCtx *c = static_cast<DbCallCtx *>(ctx);
	if (const char *p = LSMessageGetPayload(reply)) {
		c->payload = QByteArray(p);
	}
	c->gotReply = true;
	if (c->loop) {
		g_main_loop_quit(c->loop);
	}
	return true;
}

inline gboolean dbTimeoutCallback(gpointer data)
{
	g_main_loop_quit(static_cast<GMainLoop *>(data));
	return G_SOURCE_REMOVE;
}

} // namespace detail

// One synchronous db8 find. payload is the full find argument, e.g.
// {"query":{"from":"com.palm.contact:1"}}. Returns the raw reply payload, or an
// empty array on failure/timeout.
inline QByteArray dbFindOnce(const QByteArray &payload, int timeoutMs)
{
	LSError lserror;
	LSErrorInit(&lserror);

	GMainContext *ctx = g_main_context_new();
	GMainLoop *loop = g_main_loop_new(ctx, FALSE);
	LSHandle *handle = nullptr;
	QByteArray result;

	// A distinct name from the persistent backends; it must be in the daemon's
	// luna role allowedNames.
	if (!LSRegister("uk.co.piggz.amazfish.pim", &handle, &lserror)) {
		qCWarning(lunaDbQueryCat) << "LSRegister failed:" << lserror.message;
		LSErrorFree(&lserror);
		g_main_loop_unref(loop);
		g_main_context_unref(ctx);
		return result;
	}

	if (!LSGmainContextAttach(handle, ctx, &lserror)) {
		qCWarning(lunaDbQueryCat) << "LSGmainContextAttach failed:" << lserror.message;
		LSErrorFree(&lserror);
		LSUnregister(handle, &lserror);
		g_main_loop_unref(loop);
		g_main_context_unref(ctx);
		return result;
	}

	detail::DbCallCtx cbctx { loop, QByteArray(), false };
	LSMessageToken token = 0;
	if (!LSCallOneReply(handle, "luna://com.webos.service.db/find",
						payload.constData(),
						&detail::dbReplyCallback, &cbctx, &token, &lserror)) {
		qCWarning(lunaDbQueryCat) << "db find failed:" << lserror.message;
		LSErrorFree(&lserror);
		LSUnregister(handle, &lserror);
		g_main_loop_unref(loop);
		g_main_context_unref(ctx);
		return result;
	}

	GSource *tsrc = g_timeout_source_new(timeoutMs > 0 ? timeoutMs : 4000);
	g_source_set_callback(tsrc, &detail::dbTimeoutCallback, loop, nullptr);
	g_source_attach(tsrc, ctx);

	g_main_loop_run(loop);

	g_source_destroy(tsrc);
	g_source_unref(tsrc);

	if (!cbctx.gotReply) {
		qCWarning(lunaDbQueryCat) << "db find timed out after" << timeoutMs << "ms";
	}
	result = cbctx.payload;

	LSCallCancel(handle, token, nullptr);
	LSUnregister(handle, &lserror);
	g_main_loop_unref(loop);
	g_main_context_unref(ctx);
	return result;
}

// Fetch the results of a db8 query, following pagination up to maxRecords. The
// query object is the value of "query" (without "page"); "from" is required.
inline QJsonArray dbFindAll(QJsonObject query, int maxRecords, int timeoutMs)
{
	QJsonArray all;
	QString page;

	// Bound the page loop so a wrong "next" field can never spin forever.
	for (int guard = 0; guard < 64 && all.size() < maxRecords; ++guard) {
		if (!page.isEmpty()) {
			query.insert(QStringLiteral("page"), page);
		}
		QJsonObject arg;
		arg.insert(QStringLiteral("query"), query);

		const QByteArray payload = QJsonDocument(arg).toJson(QJsonDocument::Compact);
		const QByteArray reply = dbFindOnce(payload, timeoutMs);
		if (reply.isEmpty()) {
			break;
		}

		const QJsonObject obj = QJsonDocument::fromJson(reply).object();
		if (!obj.value(QStringLiteral("returnValue")).toBool()) {
			qCWarning(lunaDbQueryCat) << "db find returned error:" << reply;
			break;
		}

		const QJsonArray results = obj.value(QStringLiteral("results")).toArray();
		for (const QJsonValue &v : results) {
			all.append(v);
		}

		// db8 returns "next" while more pages remain.
		page = obj.value(QStringLiteral("next")).toString();
		if (page.isEmpty() || results.isEmpty()) {
			break;
		}
	}

	return all;
}

} // namespace luneos
} // namespace watchfish

#endif // WATCHFISH_LUNADBQUERY_LUNEOS_H
