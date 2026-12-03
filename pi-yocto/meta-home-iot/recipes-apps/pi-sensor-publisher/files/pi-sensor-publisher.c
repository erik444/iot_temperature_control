/*
 * pi-sensor-publisher: read Pi2's temperature and publish it over MQTT.
 *
 * The program reads /dev/pi-sensor one time each interval. The pi-sensor
 * kernel module gives one line, for example "21.13\n". The program sends
 * the value as JSON to the local mosquitto broker:
 *
 *   topic:   pi2-sensor-node/sensor
 *   payload: {"temperature_c":21.13}
 *
 * The topic and payload use the same format as the ESP32 node
 * (esp32-sensor-node/sensor). A subscriber can process both nodes with
 * the same code.
 *
 * libmosquitto runs the network loop in its own thread
 * (mosquitto_loop_start). That thread sends keepalive pings and connects
 * again after a broker restart. The main thread only reads the sensor and
 * calls mosquitto_publish().
 *
 * Usage: pi-sensor-publisher [-h host] [-p port] [-t topic] [-i seconds]
 */

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include <mosquitto.h>

#define SENSOR_PATH        "/dev/pi-sensor"
#define DEFAULT_HOST       "localhost"
#define DEFAULT_PORT       1883
#define DEFAULT_TOPIC      "pi2-sensor-node/sensor"
#define DEFAULT_INTERVAL_S 1
#define CLIENT_ID          "pi2-sensor-node"
#define KEEPALIVE_S        60

/* The signal handler sets this flag. The main loop then stops. */
static volatile sig_atomic_t keep_running = 1;

static void handle_signal(int sig)
{
	(void)sig;
	keep_running = 0;
}

/* The network thread calls this after each connect attempt. */
static void on_connect(struct mosquitto *mosq, void *obj, int rc)
{
	(void)mosq;
	(void)obj;
	if (rc == 0)
		syslog(LOG_INFO, "connected to broker");
	else
		syslog(LOG_WARNING, "connect failed: %s", mosquitto_connack_string(rc));
}

/* The network thread calls this when the connection closes. */
static void on_disconnect(struct mosquitto *mosq, void *obj, int rc)
{
	(void)mosq;
	(void)obj;
	if (rc != 0)
		syslog(LOG_WARNING, "lost broker connection, reconnecting");
}

/*
 * Read one value from the sensor into buf, without the newline.
 * The driver starts a new conversion on each read at offset 0.
 * Thus the function opens and closes the device each time.
 * Return 0 on success, -1 on error.
 */
static int read_sensor(char *buf, size_t size)
{
	int fd = open(SENSOR_PATH, O_RDONLY);
	if (fd < 0) {
		syslog(LOG_ERR, "open %s: %s", SENSOR_PATH, strerror(errno));
		return -1;
	}

	ssize_t n = read(fd, buf, size - 1);
	int read_errno = errno;
	close(fd);

	if (n <= 0) {
		syslog(LOG_ERR, "read %s: %s", SENSOR_PATH,
		       n < 0 ? strerror(read_errno) : "no data");
		return -1;
	}

	buf[n] = '\0';
	buf[strcspn(buf, "\r\n")] = '\0';
	return 0;
}

int main(int argc, char *argv[])
{
	const char *host = DEFAULT_HOST;
	const char *topic = DEFAULT_TOPIC;
	int port = DEFAULT_PORT;
	int interval_s = DEFAULT_INTERVAL_S;
	int opt;

	while ((opt = getopt(argc, argv, "h:p:t:i:")) != -1) {
		switch (opt) {
		case 'h': host = optarg; break;
		case 'p': port = atoi(optarg); break;
		case 't': topic = optarg; break;
		case 'i': interval_s = atoi(optarg); break;
		default:
			fprintf(stderr, "usage: %s [-h host] [-p port] [-t topic] [-i seconds]\n",
				argv[0]);
			return EXIT_FAILURE;
		}
	}
	if (port <= 0 || interval_s <= 0) {
		fprintf(stderr, "port and interval must be positive\n");
		return EXIT_FAILURE;
	}

	/* The init script starts the program in the background, so log to syslog. */
	openlog("pi-sensor-publisher", LOG_PID | LOG_PERROR, LOG_DAEMON);

	struct sigaction sa = { .sa_handler = handle_signal };
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);

	mosquitto_lib_init();

	/* clean_session = true: the broker keeps no state for this client. */
	struct mosquitto *mosq = mosquitto_new(CLIENT_ID, true, NULL);
	if (!mosq) {
		syslog(LOG_ERR, "mosquitto_new failed");
		mosquitto_lib_cleanup();
		return EXIT_FAILURE;
	}
	mosquitto_connect_callback_set(mosq, on_connect);
	mosquitto_disconnect_callback_set(mosq, on_disconnect);

	/* Wait 1 s before the first reconnect, then double up to 30 s. */
	mosquitto_reconnect_delay_set(mosq, 1, 30, true);

	/*
	 * connect_async does not block. The network thread completes the
	 * connection. If the broker is not ready yet, the thread tries again.
	 */
	int rc = mosquitto_connect_async(mosq, host, port, KEEPALIVE_S);
	if (rc != MOSQ_ERR_SUCCESS)
		syslog(LOG_WARNING, "connect to %s:%d: %s (will retry)",
		       host, port, mosquitto_strerror(rc));

	rc = mosquitto_loop_start(mosq);
	if (rc != MOSQ_ERR_SUCCESS) {
		syslog(LOG_ERR, "loop_start: %s", mosquitto_strerror(rc));
		mosquitto_destroy(mosq);
		mosquitto_lib_cleanup();
		return EXIT_FAILURE;
	}

	syslog(LOG_INFO, "publishing %s to %s:%d topic %s every %d s",
	       SENSOR_PATH, host, port, topic, interval_s);

	while (keep_running) {
		char value[32];
		char payload[64];

		if (read_sensor(value, sizeof(value)) == 0) {
			int len = snprintf(payload, sizeof(payload),
					   "{\"temperature_c\":%s}", value);

			/* QoS 0, not retained. The same settings as the ESP32 node. */
			rc = mosquitto_publish(mosq, NULL, topic, len, payload, 0, false);
			if (rc != MOSQ_ERR_SUCCESS && rc != MOSQ_ERR_NO_CONN)
				syslog(LOG_WARNING, "publish: %s", mosquitto_strerror(rc));
		}

		/* A signal stops sleep() early, so shutdown is fast. */
		sleep(interval_s);
	}

	syslog(LOG_INFO, "stopping");
	mosquitto_disconnect(mosq);
	mosquitto_loop_stop(mosq, false);
	mosquitto_destroy(mosq);
	mosquitto_lib_cleanup();
	closelog();
	return EXIT_SUCCESS;
}
