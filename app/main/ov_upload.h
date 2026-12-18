/* openvelo: receive a GPX route from a phone. SPDX-License-Identifier: GPL-3.0-or-later
 * The device opens its own WPA2 network and a one-page web server; nothing is stored about the network and
 * the radio is off again after ov_upload_stop(). Files from the phone only go to openvelo/routes/, never overwriting;
 * the phone may download the rides of openvelo/rides/, read only. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define OV_UPLOAD_URL "http://192.168.4.1"

typedef struct {
    char ssid[24];
    char password[12];       /* new at every start */
    char message[64];        /* what is happening, to show */
    char received[40];       /* last stored file name, "" = none yet */
    bool ready;              /* network and server are up */
} ov_upload_info_t;

/* Names typed on the phone page: the rider's and one per bike (by position in the bike list). An empty text
 * means "leave as it is". The web server only stores them; the screen task takes them with ov_upload_take_profile(). */
#define OV_UPLOAD_BIKES 6
#define OV_UPLOAD_ACTS  8   /* = OV_PROFILES_MAX, in the order of the list */
#define OV_UPLOAD_TEXT 24
typedef struct {
    char name[OV_UPLOAD_TEXT];
    char bike[OV_UPLOAD_BIKES][OV_UPLOAD_TEXT];
    char activity[OV_UPLOAD_ACTS][OV_UPLOAD_TEXT];
} ov_upload_profile_t;

/* A Wi-Fi network typed on the phone page (name and password of the rider's own router). */
typedef struct { char ssid[33]; char pass[65]; } ov_upload_wifi_t;
/* true once when the phone sent a network since the last call */
bool ov_upload_take_wifi(ov_upload_wifi_t *out);

void ov_upload_start(void);
/* true once, with the names, when the phone sent some since the last call */
bool ov_upload_take_profile(ov_upload_profile_t *out);
void ov_upload_stop(void);
void ov_upload_info(ov_upload_info_t *out);
