#pragma once

/* WiFi + plaintext MQTT publish behind the fixed mqtt_link_* slot used by
   communication_task.c. Brings up WiFi station mode and the MQTT client
   in the background (non-blocking -- the fan/LED/sensor components must
   not wait on the network to start working), then publishes the latest
   sensor_state reading as JSON each handler call once connected.
   Plaintext/no-auth for now: Phase 1 pipeline validation against a
   throwaway mosquitto broker on the Mac, ahead of the Pi + mTLS broker in
   a later phase. */

void mqtt_link_init(void);
void mqtt_link_handler(void);
