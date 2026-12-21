/* Versioned, local 32-bit little-endian frame dump. No live pointers. */
#define PACKET_MAGIC 0x31464347UL
#define PACKET_MAX 16384
#define PACKET_PALS 16
typedef struct {DWORD id,a[8],data[36];} PacketCall;
typedef struct {
    PacketCall calls[ID_COUNT];
    DWORD present[ID_COUNT],hasPal,pal[256];
} PacketState;
typedef struct {
    DWORD magic,count,palCount;
    PacketState initial;
    DWORD pals[PACKET_PALS][256];
    BYTE tmu[2UL<<20];
    PacketCall cmd[PACKET_MAX];
} PacketFrame;
