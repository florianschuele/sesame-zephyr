/*
 * Sesame – communication: HTTP.
 *
 * The HTTP interface of the Arduino original, so that its web page, the
 * companion app and scripts written for it keep working:
 *
 *   /                      controller page (also for every unknown path,
 *                          which makes the captive portal work)
 *   /cmd                   ?go=<dir> | ?pose=<name> | ?stop | ?motor=<n>&value=<deg>
 *   /getSettings           settings as JSON
 *   /setSettings           ?frameDelay= &walkCycles= &motorCurrentDelay= &faceFps=
 *   /api/status            state as JSON
 *   /api/command           POST {"command": "...", "face": "..."}
 *   /api/wifi/scan         networks in range
 *   /api/wifi/connect      POST ssid=...&password=...
 *   /api/wifi/status       state of the connection to another network
 *
 * Paths, parameters, status codes and response texts are the ones of the
 * original. Like the shell, this module has no logic of its own: commands
 * go to input_chan (network requests to wifi_cmd_chan) and all state is
 * read from the channels.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>
#include "http_util.h"

LOG_MODULE_REGISTER(comm_http, LOG_LEVEL_INF);

#ifdef CONFIG_NET_HOSTNAME
#define HOSTNAME CONFIG_NET_HOSTNAME
#else
#define HOSTNAME "sesame-robot"
#endif

#define BODY_MAX  384
#define REPLY_MAX 448
#define ARG_MAX   96
#define CHAN_WAIT K_MSEC(100)

static const uint8_t index_html[] = {
#include "index.html.inc"
};

struct request;

/* One per path. The server passes a resource to one client at a time, so
 * the body buffer needs no further protection. A body may arrive in several
 * pieces, with requests for other paths in between – hence one buffer per
 * path, but only for the paths that take a body at all.
 */
struct endpoint {
	void (*handle)(struct request *req);
	char *body;      /* BODY_MAX + 1 bytes, NULL: bodies are ignored */
	size_t body_len; /* stored in body */
	size_t received; /* sent by the client, may be more */
};

/* Responses are sent before the handler is called again (the server sends
 * right after the callback returns, and it has a single thread), so one
 * buffer serves all paths.
 */
static char reply_buf[REPLY_MAX];

struct request {
	struct endpoint *ep;
	enum http_method method;
	const char *body;  /* terminated, "" if there is none */
	const char *path;  /* complete URL as sent by the client */
	const char *query; /* part after '?', "" if there is none */
	struct http_response_ctx *rsp;
};

/* ---- Responses ------------------------------------------------------- */

static const struct http_header hdr_text[] = {{"Content-Type", "text/plain"}};
static const struct http_header hdr_json[] = {{"Content-Type", "application/json"}};
static const struct http_header hdr_html[] = {{"Content-Type", "text/html"}};

static void reply_raw(struct request *req, enum http_status status,
		      const struct http_header *type, const void *body, size_t len)
{
	req->rsp->status = status;
	req->rsp->headers = type;
	req->rsp->header_count = 1;
	req->rsp->body = body;
	req->rsp->body_len = len;
	req->rsp->final_chunk = true;
}

static void reply(struct request *req, enum http_status status, const struct http_header *type,
		  const char *text)
{
	reply_raw(req, status, type, text, strlen(text));
}

/* ---- Request parameters ---------------------------------------------- */

/* Parameter from the URL or from a form body, like server.arg() in the original. */
static bool arg(const struct request *req, const char *name, char *out, size_t out_size)
{
	out[0] = 0;
	return http_find_param(req->query, name, out, out_size) ||
	       http_find_param(req->body, name, out, out_size);
}

/* ---- Commands -------------------------------------------------------- */

static bool publish(struct input_msg *in)
{
	in->source = INPUT_SRC_HTTP;

	int err = zbus_chan_pub(&input_chan, in, CHAN_WAIT);

	if (err) {
		LOG_WRN("input_chan: %d", err);
	}
	return err == 0;
}

/* The original stores any text as the current command. A text it does not
 * know moves nothing, but it ends a running walk – so it is a stop here.
 */
static void send_command(const char *name)
{
	int action = motion_action_from_name(name);
	struct input_msg in = {.type = INPUT_MOTION, .action = MOTION_STOP};

	if (action > MOTION_SERVO) {
		in.action = action;
	}
	publish(&in);
}

/* The original shows its default face for a name it does not know. */
static void send_face(const char *name)
{
	int face = face_from_name(name);
	struct input_msg in = {.type = INPUT_FACE, .face = face < 0 ? FACE_DEFAULT : face};

	publish(&in);
}

static void handle_cmd(struct request *req)
{
	char value[ARG_MAX];
	char motor[ARG_MAX];

	if (arg(req, "pose", value, sizeof(value)) || arg(req, "go", value, sizeof(value))) {
		send_command(value);
	} else if (arg(req, "stop", value, sizeof(value))) {
		send_command("stop");
	} else if (arg(req, "motor", motor, sizeof(motor)) &&
		   arg(req, "value", value, sizeof(value))) {
		/* Number 1..8 or name R1..L4 */
		long number = http_to_int(motor);
		long angle = http_to_int(value);
		int id = (number >= 1 && number <= SERVO_COUNT) ? number - 1
								  : servo_from_name(motor);

		if (id < 0 || angle < 0 || angle > 180) {
			reply(req, HTTP_400_BAD_REQUEST, hdr_text, "Invalid motor or angle");
			return;
		}

		struct input_msg in = {.type = INPUT_SERVO, .servo = {.id = id, .angle = angle}};

		publish(&in);
	} else {
		reply(req, HTTP_400_BAD_REQUEST, hdr_text, "Bad Args");
		return;
	}

	/* Answer at once, the movement runs on its own. */
	reply(req, HTTP_200_OK, hdr_text, "OK");
}

static void handle_get_settings(struct request *req)
{
	struct settings_msg s = {0};

	zbus_chan_read(&settings_chan, &s, CHAN_WAIT);
	snprintf(reply_buf, sizeof(reply_buf),
		 "{\"frameDelay\":%u,\"walkCycles\":%u,\"motorCurrentDelay\":%u,\"faceFps\":%u}",
		 s.frame_delay_ms, s.walk_cycles, s.motor_delay_ms, s.face_fps);
	reply(req, HTTP_200_OK, hdr_json, reply_buf);
}

static void handle_set_settings(struct request *req)
{
	static const struct {
		const char *name;
		enum setting_id id;
	} settings[] = {
		{"frameDelay", SETTING_FRAME_DELAY},
		{"walkCycles", SETTING_WALK_CYCLES},
		{"motorCurrentDelay", SETTING_MOTOR_DELAY},
		{"faceFps", SETTING_FACE_FPS},
	};
	char value[ARG_MAX];

	/* Other parameters (the page also sends motorSpeed) are ignored. */
	for (size_t i = 0; i < ARRAY_SIZE(settings); i++) {
		if (arg(req, settings[i].name, value, sizeof(value))) {
			struct input_msg in = {
				.type = INPUT_SETTING,
				.setting = {.id = settings[i].id, .value = http_to_int(value)},
			};

			publish(&in);
		}
	}
	reply(req, HTTP_200_OK, hdr_text, "OK");
}

static void handle_status(struct request *req)
{
	/* Zeroed: should a channel be busy for too long, the answer is at
	 * least well defined.
	 */
	struct motion_state_msg motion = {0};
	struct face_state_msg face = {0};
	struct net_state_msg net = {0};
	char *out = reply_buf;
	size_t size = sizeof(reply_buf);
	size_t n;

	zbus_chan_read(&motion_state_chan, &motion, CHAN_WAIT);
	zbus_chan_read(&face_state_chan, &face, CHAN_WAIT);
	zbus_chan_read(&net_state_chan, &net, CHAN_WAIT);

	n = http_append(out, size, 0,
			"{\"currentCommand\":\"%s\",\"currentFace\":\"%s\","
			"\"networkConnected\":%s,\"apIP\":\"%u.%u.%u.%u\"",
			/* "stop" is never a current command in the original */
			motion.action <= MOTION_SERVO ? "" : motion_action_name(motion.action),
			face_name(face.face), net.sta_connected ? "true" : "false", net.ap_ip[0],
			net.ap_ip[1], net.ap_ip[2], net.ap_ip[3]);
	if (net.sta_connected) {
		n = http_append(out, size, n, ",\"networkIP\":\"%u.%u.%u.%u\"", net.sta_ip[0],
				net.sta_ip[1], net.sta_ip[2], net.sta_ip[3]);
	}
	http_append(out, size, n, "}");
	reply(req, HTTP_200_OK, hdr_json, out);
}

static void handle_command(struct request *req)
{
	char command[ARG_MAX];
	char face[ARG_MAX];
	bool has_command;
	bool has_face;

	if (req->method != HTTP_POST) {
		reply(req, HTTP_405_METHOD_NOT_ALLOWED, hdr_json,
		      "{\"error\":\"Method not allowed\"}");
		return;
	}

	has_command = http_json_string(req->body, "command", command, sizeof(command));
	has_face = http_json_string(req->body, "face", face, sizeof(face));

	if (!has_command && strstr(req->body, "\"command\"") != NULL) {
		reply(req, HTTP_400_BAD_REQUEST, hdr_json,
		      "{\"error\":\"Invalid command format\"}");
		return;
	}
	if (!has_command && !has_face) {
		reply(req, HTTP_400_BAD_REQUEST, hdr_json,
		      "{\"error\":\"Missing command field\"}");
		return;
	}

	/* Face first: a movement may replace it with its own. */
	if (has_face && face[0] != 0) {
		send_face(face);
	}
	if (!has_command) {
		reply(req, HTTP_200_OK, hdr_json,
		      "{\"status\":\"ok\",\"message\":\"Face updated\"}");
		return;
	}

	send_command(command);
	reply(req, HTTP_200_OK, hdr_json,
	      strcmp(command, "stop") == 0 ? "{\"status\":\"ok\",\"message\":\"Command stopped\"}"
					   : "{\"status\":\"ok\",\"message\":\"Command executed\"}");
}

/* ---- Wi-Fi setup ----------------------------------------------------- */

static void wifi_command(enum wifi_cmd_type type, const char *ssid, const char *psk)
{
	static struct wifi_cmd_msg cmd; /* only used by the server thread */

	memset(&cmd, 0, sizeof(cmd));
	cmd.type = type;
	strncpy(cmd.ssid, ssid, sizeof(cmd.ssid) - 1);
	strncpy(cmd.psk, psk, sizeof(cmd.psk) - 1);

	int err = zbus_chan_pub(&wifi_cmd_chan, &cmd, CHAN_WAIT);

	if (err) {
		LOG_WRN("wifi_cmd_chan: %d", err);
	}
	memset(&cmd, 0, sizeof(cmd)); /* do not keep the password around */
}

/* While the scan runs: {"scanning":true}. Then once the list of networks,
 * after which the next request starts a new scan.
 */
static void handle_wifi_scan(struct request *req)
{
	static struct wifi_scan_msg scan;
	static char list[2048];
	struct net_state_msg net = {0};
	size_t n;

	memset(&scan, 0, sizeof(scan));
	zbus_chan_read(&wifi_scan_chan, &scan, CHAN_WAIT);
	zbus_chan_read(&net_state_chan, &net, CHAN_WAIT);

	if (scan.state != WIFI_SCAN_DONE) {
		/* No scan while a network is being joined. */
		if (scan.state == WIFI_SCAN_IDLE && !net.connecting) {
			wifi_command(WIFI_CMD_SCAN, "", "");
		}
		reply(req, HTTP_200_OK, hdr_json, "{\"scanning\":true}");
		return;
	}

	n = http_append(list, sizeof(list), 0, "[");
	for (int i = 0; i < scan.count && i < WIFI_SCAN_MAX; i++) {
		/* Only complete entries: room for the longest possible one
		 * (every character of the name escaped) and the closing "]"?
		 */
		if (sizeof(list) - n < WIFI_SSID_MAX * 6 + 48) {
			break;
		}
		scan.ap[i].ssid[WIFI_SSID_MAX] = 0;
		n = http_append(list, sizeof(list), n, "%s{\"ssid\":\"", i > 0 ? "," : "");
		n += http_json_escape(&list[n], sizeof(list) - n, scan.ap[i].ssid);
		n = http_append(list, sizeof(list), n, "\",\"rssi\":%d,\"secure\":%s}",
				scan.ap[i].rssi, scan.ap[i].secure ? "true" : "false");
	}
	n = http_append(list, sizeof(list), n, "]");

	wifi_command(WIFI_CMD_SCAN_RELEASE, "", "");
	reply_raw(req, HTTP_200_OK, hdr_json, list, n);
}

static void handle_wifi_connect(struct request *req)
{
	char ssid[WIFI_SSID_MAX + 1];
	char psk[WIFI_PSK_MAX + 1];
	struct net_state_msg net = {0};

	if (req->method != HTTP_POST) {
		reply(req, HTTP_405_METHOD_NOT_ALLOWED, hdr_json,
		      "{\"success\":false,\"error\":\"Method not allowed\"}");
		return;
	}

	arg(req, "ssid", ssid, sizeof(ssid));
	arg(req, "password", psk, sizeof(psk));
	zbus_chan_read(&net_state_chan, &net, CHAN_WAIT);

	if (ssid[0] == 0) {
		reply(req, HTTP_400_BAD_REQUEST, hdr_json,
		      "{\"success\":false,\"error\":\"SSID required\"}");
	} else if (net.connecting) {
		reply(req, HTTP_409_CONFLICT, hdr_json,
		      "{\"success\":false,\"error\":\"Connection attempt already in progress\"}");
	} else {
		/* The attempt runs in the network module, the page polls
		 * /api/wifi/status for the result.
		 */
		wifi_command(WIFI_CMD_CONNECT, ssid, psk);
		reply(req, HTTP_200_OK, hdr_json, "{\"success\":true,\"pending\":true}");
	}
	memset(psk, 0, sizeof(psk));
	memset(req->ep->body, 0, BODY_MAX + 1); /* held the password */
}

static void handle_wifi_status(struct request *req)
{
	static const char *const errors[] = {
		[WIFI_ERR_NOT_FOUND] = "Network not found",
		[WIFI_ERR_REJECTED] = "Wrong password or connection rejected",
		[WIFI_ERR_TIMEOUT] = "Connection timed out",
	};
	struct net_state_msg net = {0};
	char *out = reply_buf;
	size_t size = sizeof(reply_buf);
	size_t n;

	zbus_chan_read(&net_state_chan, &net, CHAN_WAIT);
	net.ssid[WIFI_SSID_MAX] = 0;

	n = http_append(out, size, 0, "{\"connected\":%s,\"connecting\":%s",
			net.sta_connected ? "true" : "false", net.connecting ? "true" : "false");
	if (net.last_error != WIFI_ERR_NONE && net.last_error < ARRAY_SIZE(errors)) {
		n = http_append(out, size, n, ",\"lastError\":\"%s\"", errors[net.last_error]);
	}
	if (net.sta_connected) {
		n = http_append(out, size, n, ",\"ssid\":\"");
		n += http_json_escape(&out[n], size - n, net.ssid);
		n = http_append(out, size, n,
				"\",\"ip\":\"%u.%u.%u.%u\",\"host\":\"" HOSTNAME ".local\","
				"\"mdns\":%s,\"rssi\":%d",
				net.sta_ip[0], net.sta_ip[1], net.sta_ip[2], net.sta_ip[3],
				net.mdns ? "true" : "false", net.rssi);
	}
	http_append(out, size, n, "}");
	reply(req, HTTP_200_OK, hdr_json, out);
}

/* Unknown paths: JSON 404 below /api/, the controller page for everything
 * else. Operating systems probe arbitrary URLs after joining a network and
 * open the page they get as the captive portal.
 */
static void handle_other(struct request *req)
{
	if (strncmp(req->path, "/api/", 5) == 0) {
		reply(req, HTTP_404_NOT_FOUND, hdr_json, "{\"error\":\"Not found\"}");
		return;
	}
	reply_raw(req, HTTP_200_OK, hdr_html, index_html, sizeof(index_html));
}

/* ---- Server ---------------------------------------------------------- */

static int on_request(struct http_client_ctx *client, enum http_transaction_status status,
		      const struct http_request_ctx *request_ctx,
		      struct http_response_ctx *response_ctx, void *user_data)
{
	struct endpoint *ep = user_data;
	bool has_body = client->method == HTTP_POST || client->method == HTTP_PUT ||
			client->method == HTTP_PATCH;

	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		ep->body_len = 0;
		ep->received = 0;
		return 0;
	}

	/* For requests without a body the server passes the URL parameters
	 * as data. They are taken from the URL below.
	 */
	if (has_body && ep->body != NULL && request_ctx->data_len > 0) {
		size_t len = request_ctx->data_len;

		/* Not more than the announced body: the data may already
		 * contain the next request of the same connection.
		 */
		if (client->content_len > 0) {
			len = MIN(len, client->content_len - MIN(ep->received, client->content_len));
		}
		ep->received += len;

		size_t n = MIN(len, BODY_MAX - ep->body_len);

		memcpy(&ep->body[ep->body_len], request_ctx->data, n);
		ep->body_len += n;
	}
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}

	bool too_large = ep->received > BODY_MAX;

	if (ep->body != NULL) {
		ep->body[ep->body_len] = 0;
	}
	ep->body_len = 0;
	ep->received = 0;

	if (too_large) {
		/* Working with the first part of it, e.g. of a password,
		 * would be worse than refusing.
		 */
		memset(ep->body, 0, BODY_MAX + 1);
		response_ctx->status = HTTP_413_PAYLOAD_TOO_LARGE;
		response_ctx->headers = hdr_text;
		response_ctx->header_count = 1;
		response_ctx->body = (const uint8_t *)"Body too large";
		response_ctx->body_len = sizeof("Body too large") - 1;
		response_ctx->final_chunk = true;
		return 0;
	}

	const char *path = (const char *)client->url_buffer;
	const char *mark = strchr(path, '?');
	struct request req = {
		.ep = ep,
		.method = client->method,
		.body = ep->body != NULL ? ep->body : "",
		.path = path,
		.query = mark != NULL ? mark + 1 : "",
		.rsp = response_ctx,
	};

	ep->handle(&req);
	return 0;
}

/* The original accepts every method on every path. */
#define ANY_METHOD                                                                                 \
	(BIT(HTTP_GET) | BIT(HTTP_HEAD) | BIT(HTTP_POST) | BIT(HTTP_PUT) | BIT(HTTP_PATCH) |       \
	 BIT(HTTP_DELETE) | BIT(HTTP_OPTIONS))

#define ENDPOINT(_name, _handler, _body)                                                           \
	static struct endpoint _name##_endpoint = {.handle = _handler, .body = _body};             \
	static struct http_resource_detail_dynamic _name##_detail = {                              \
		.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,                                     \
			   .bitmask_of_supported_http_methods = ANY_METHOD},                       \
		.cb = on_request,                                                                  \
		.user_data = &_name##_endpoint,                                                    \
	}

/* A path whose handler only looks at the URL. */
#define ROUTE(_name, _path, _handler)                                                              \
	ENDPOINT(_name, _handler, NULL);                                                           \
	HTTP_RESOURCE_DEFINE(_name##_resource, sesame_http, _path, &_name##_detail)

/* A path whose handler also takes a form or JSON body. */
#define ROUTE_WITH_BODY(_name, _path, _handler)                                                    \
	static char _name##_body[BODY_MAX + 1];                                                    \
	ENDPOINT(_name, _handler, _name##_body);                                                   \
	HTTP_RESOURCE_DEFINE(_name##_resource, sesame_http, _path, &_name##_detail)

ENDPOINT(other, handle_other, NULL);

static uint16_t http_port = CONFIG_SESAME_HTTP_PORT;

HTTP_SERVICE_DEFINE(sesame_http, NULL, &http_port, CONFIG_HTTP_SERVER_MAX_CLIENTS, 4, NULL,
		    &other_detail.common, NULL);

ROUTE_WITH_BODY(cmd, "/cmd", handle_cmd);
ROUTE(get_settings, "/getSettings", handle_get_settings);
ROUTE_WITH_BODY(set_settings, "/setSettings", handle_set_settings);
ROUTE(status, "/api/status", handle_status);
ROUTE_WITH_BODY(command, "/api/command", handle_command);
ROUTE(wifi_scan, "/api/wifi/scan", handle_wifi_scan);
ROUTE_WITH_BODY(wifi_connect, "/api/wifi/connect", handle_wifi_connect);
ROUTE(wifi_status, "/api/wifi/status", handle_wifi_status);

/* Announce the server like MDNS.addService("http", "tcp", 80) in the original. */
#ifdef CONFIG_MDNS_RESPONDER_DNS_SD
#include <zephyr/net/dns_sd.h>

DNS_SD_REGISTER_TCP_SERVICE(sesame_http_sd, HOSTNAME, "_http", "local", DNS_SD_EMPTY_TXT,
			    CONFIG_SESAME_HTTP_PORT);
#endif

static int comm_http_init(void)
{
	int err = http_server_start();

	if (err) {
		LOG_ERR("HTTP server: %d", err);
	} else {
		LOG_INF("HTTP server on port %u", http_port);
	}
	return 0;
}

SYS_INIT(comm_http_init, APPLICATION, 90);
