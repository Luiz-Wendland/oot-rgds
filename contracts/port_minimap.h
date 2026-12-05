#ifndef PORT_MINIMAP_H
#define PORT_MINIMAP_H
#define PORT_MINIMAP_MAX_MARKS 16
typedef struct {
    unsigned int serial;
    const void* tex;
    unsigned char fmt;
    unsigned char r, g, b;
    short w, h;
    short x, y;
    unsigned char compass;
    float playerX, playerY;
    short playerYaw;
    float startX, startY;
    short startYaw;
    unsigned char numIcons;
    short iconX[2], iconY[2];
    unsigned char numMarks;
    unsigned char markType[PORT_MINIMAP_MAX_MARKS];
    short markX[PORT_MINIMAP_MAX_MARKS], markY[PORT_MINIMAP_MAX_MARKS];
} PortMinimap;
#define PORT_MINIMAP_I4 1
#define PORT_MINIMAP_IA4 2
extern PortMinimap gPortMinimap;
extern int gPortMinimapOnBottom;
extern const unsigned char* gPortHudIconSeg;
extern unsigned int gPortHudSerial;
extern int gPortHudKeys, gPortHudNavi, gPortHudTop;
extern volatile int gPortTouchOcarina, gPortTouchBoots, gPortTouchPage;
/* Phase 2 touch requests (game thread consumes during safe normal play). */
extern volatile int gPortTouchAssignC;    /* 0..2 = C-Left/Down/Right, -1 = none */
extern volatile int gPortTouchAssignSlot; /* 0..23 = inventory slot, -1 = none */
extern volatile int gPortTouchEquip;      /* (type << 4) | val, -1 = none */
#define PORT_FLOOR_MAX 8
typedef struct {
    unsigned int serial;
    int numFloors;
    unsigned char slot[PORT_FLOOR_MAX];
    unsigned char label[PORT_FLOOR_MAX];
    int curSlot, mapSlot;
    const unsigned char* tex;
    unsigned short pal[16];
    int curRoomIndex;
} PortFloorMap;
extern PortFloorMap gPortFloorMap;
extern volatile int gPortFloorReq;
#define PORT_INV_SLOTS 24
#define PORT_EQUIP_TYPES 4
typedef struct {
    int valid, rupees, keys, health, healthCapacity, magic, magicCapacity, boots, ocarina;
    unsigned char cItem[3], cDisabled[3];
    short cAmmo[3];
    /* Phase 2 state (all read from SaveContext / PlayState under original rules). */
    int linkAge;          /* 0 = adult, 1 = child */
    int walletCapacity;   /* 99, 200, 500 */
    unsigned char bItem, bDisabled;
    unsigned char invItems[PORT_INV_SLOTS];
    short invAmmo[PORT_INV_SLOTS];
    unsigned char cSlots[3];
    unsigned char equipVal[PORT_EQUIP_TYPES];
    unsigned short equipOwned;
    unsigned char bgsFlag;
    unsigned int questItems;
    short gsTokens;
    unsigned char dungeonItems; /* bit 0=boss key, 1=compass, 2=map */
    unsigned char agonyActive;
    unsigned char targetActive;
    short targetHp, targetMaxHp;
    unsigned char touchSafe;
} PortHudInfo;
void Port_GetHudInfo(PortHudInfo* h);
#endif
