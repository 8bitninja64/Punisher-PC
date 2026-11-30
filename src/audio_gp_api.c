/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "audio_gp_transport.h"
#ifndef PUNISHER_GP_BACKEND_NAME
#define PUNISHER_GP_BACKEND_NAME "xemu-c"
#endif
static const PunisherGpApi api={1,sizeof(PunisherGpApi),PUNISHER_GP_BACKEND_NAME,
    punisher_gp_create,punisher_gp_destroy,punisher_gp_read,punisher_gp_write,
    punisher_gp_frame,punisher_gp_fault,punisher_gp_cycles};
const PunisherGpApi *punisher_gp_get_api(void){return &api;}
