#ifndef RETROPLORE_EXTERNAL_DRIVER_H
#define RETROPLORE_EXTERNAL_DRIVER_H

/* The external transport is loaded after the embedded IOPRP, which supplies its BDM exports. */
#define RETROPLORE_MODULE_ID_BDM_TRANSPORT 0x20u

#define RETROPLORE_MX4SIO_MODULE "mx4sio_bd_mini.irx"
/* PS2SDK's raw BDM identity. Its filesystem path prefix is mx4sio. */
#define RETROPLORE_MX4SIO_DRIVER "sdc"

typedef struct {
    void *data;
    unsigned int size;
} retroplore_external_driver_t;

#endif
