/* Compiled twice with the actual per-actor service bindings. */
#ifdef RGDS_DAMPE_DROP
void dig(PlayState *play,s32 *result,u8 *valid) {
    struct Dig {s32 currentReward; u8 validDigHere;} state={3,1}, *this=&state;
    Vec3f pos={0};
    if (!GET_ITEMGETINF(ITEMGETINF_1C)) {
        SET_ITEMGETINF(ITEMGETINF_1C);
        this->currentReward=4;
    }
    Item_DropCollectible(play,&pos,this->currentReward==4?ITEM00_HEART_PIECE:ITEM00_RUPEE_PURPLE);
    *result=this->currentReward;
    *valid=this->validDigHere;
}
#else
void dig(PlayState *,s32 *,u8 *);
static PlayState game;
static EnItem00 prize;
static int enabled=1, fail, updates, collected;
SaveContext gSaveContext;
int PortRgds_FixGravediggingTourEnabled(void){return enabled;}
void EnItem00_Update(Actor *actor,PlayState *play){
    EnItem00 *this=(EnItem00*)actor;
    ++updates;
    if (actor->parent) Flags_SetCollectible(play,0);
}
#undef Flags_SetCollectible
void Flags_SetCollectible(PlayState *play,s32 flag){(void)play;(void)flag;++collected;}
EnItem00 *Item_DropCollectible(PlayState *play,Vec3f *pos,s16 id){
    (void)pos;
    if (fail || id!=ITEM00_HEART_PIECE) return NULL;
    prize.actor.id=ACTOR_EN_ITEM00;
    prize.actor.params=id;
    prize.actor.update=EnItem00_Update;
    play->actorCtx.actorLists[ACTORCAT_MISC].head=&prize.actor;
    return &prize;
}
int main(void){
    s32 result; u8 valid;
    game.sceneId=SCENE_GRAVEYARD;
    fail=1; dig(&game,&result,&valid);
    if(valid || result!=-1 || GET_ITEMGETINF(ITEMGETINF_1C)) return 1;
    fail=0; dig(&game,&result,&valid);
    if(!valid || result!=4 || GET_ITEMGETINF(ITEMGETINF_1C)) return 2;
    prize.actor.update(&prize.actor,&game);
    if(updates!=1 || collected || GET_ITEMGETINF(ITEMGETINF_1C)) return 3;
    prize.actor.update=NULL;
    dig(&game,&result,&valid);
    if(result!=4) return 4;
    enabled=0; dig(&game,&result,&valid);
    if(result!=3 || GET_ITEMGETINF(ITEMGETINF_1C)) return 5;
    prize.actor.parent=&prize.actor;
    prize.actor.update(&prize.actor,&game);
    if(!GET_ITEMGETINF(ITEMGETINF_1C) || collected!=1) return 6;
    prize.actor.update=NULL;
    dig(&game,&result,&valid);
    if(result!=3) return 7;
    gSaveContext.save.info.itemGetInf[ITEMGETINF_INDEX(ITEMGETINF_1C)]=0;
    prize.actor.update=EnItem00_Update;
    prize.actor.update(&prize.actor,&game);
    if(GET_ITEMGETINF(ITEMGETINF_1C)) return 9;
    dig(&game,&result,&valid);
    if(result!=4 || prize.actor.update!=EnItem00_Update || !GET_ITEMGETINF(ITEMGETINF_1C)) return 10;
    enabled=1; dig(&game,&result,&valid);
    if(result!=3) return 11;
    enabled=0; gSaveContext.save.info.itemGetInf[ITEMGETINF_INDEX(ITEMGETINF_1C)]=0;
    fail=1; dig(&game,&result,&valid);
    if(result!=4 || !GET_ITEMGETINF(ITEMGETINF_1C)) return 8;
    return 0;
}
#endif
