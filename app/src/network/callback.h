#ifndef CALLBACK_H
#define CALLBACK_H

#include "../external/mongoose.h"

void server_callback(struct mg_connection* c, int ev, void *ev_data);
// One message of the game server, as it came. Also given the made-up ones of the settings' preview.
struct tenv;
void got_packet(struct tenv* env, uint8_t* a, int a_len);

#endif