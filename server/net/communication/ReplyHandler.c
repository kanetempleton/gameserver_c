#include <stdlib.h>
#include "ReplyHandler.h"
#include <string.h>
#include "Codes.h"
#include <stdio.h>
#include "../../game/login/Database.h"
#include "SendMessage.h"
#include <math.h>
#include "../../game/map/MapData.h"
#include "../../game/game.h"

/* ------------------------------------------------------------------------
 * Security notes (the server is reachable from the internet via the
 * website's WebSocket relay):
 *  - The player a packet acts on is always the one logged in on *this*
 *    connection. The player id the client includes is ignored, so nobody can
 *    move, chat or log out as someone else.
 *  - Every string from the network is length-checked before it is copied.
 *  - Moves must be to an adjacent tile inside the world.
 *  - Map editing (the in-game map builder) is limited to the usernames listed
 *    in the GAME_ADMINS environment variable, e.g. GAME_ADMINS=kane
 * ---------------------------------------------------------------------- */

#define WORLD_MAX_COORD 100000
#define MAP_DATA_LEN (MAP_WIDTH * MAP_HEIGHT * 3)
#define CHAT_MAX_LEN 200

static int isAdmin(const char* name) {
    const char* admins = getenv("GAME_ADMINS");
    if (admins == NULL || *admins == '\0')
        return 0;
    char list[256];
    snprintf(list, sizeof(list), "%s", admins);
    for (char* tok = strtok(list, ", "); tok != NULL; tok = strtok(NULL, ", ")) {
        if (strcmp(tok, name) == 0)
            return 1;
    }
    return 0;
}

static Player* playerOnline(const char* name) {
    for (int i = 0; i < *(mainGame->nextPlayerId) && i < MAX_PLAYERS; i++) {
        Player* p = mainGame->players[i];
        if (p != NULL && strcmp(p->playerName, name) == 0)
            return p;
    }
    return NULL;
}

static int freePlayerSlot(void) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (mainGame->players[i] == NULL)
            return 1;
    }
    return 0;
}

char* getReply(Server* s, int from, char* rcv) {
    /* Split the packet into its words first (isAdmin() also uses strtok). */
    char* words[8];
    int n = 0;
    for (char* tok = strtok(rcv, SPLIT); tok != NULL && n < 8; tok = strtok(NULL, SPLIT))
        words[n++] = tok;

    if (n < 3 || strcmp(words[0], CLIENT_SIGNATURE) != 0) {
        printf("invalid packet. kicking\n");
        return BAD_PACKET;
    }
    const char* action = words[2];
    Player* me = getPlayer_fd(mainGame, from);   /* who is on this connection */

    /* ---------------- login ---------------- */
    if (strcmp(action, LOGIN_REQUEST) == 0) {
        if (me != NULL || n < 5)
            return "";                              /* already logged in / malformed */
        const char* name = words[3];
        const char* pass = words[4];
        if (!validUsername(name) || !validPassword(pass)) {
            messageToClient(from, INVALID_LOGIN);
            return "";
        }
        if (playerOnline(name) != NULL || !freePlayerSlot()) {
            printf("%s is already online or the server is full\n", name);
            messageToClient(from, INVALID_LOGIN);
            return "";
        }
        int result = loginCheck((char*)name, (char*)pass);
        if (result == LOGIN_SUCCESS || result == LOGIN_NEW) {
            printf("%s has %s.\n", name, result == LOGIN_NEW ? "created a profile" : "successfully logged in");
            Player* p = newPlayer();
            initPlayer(p, (char*)name, from, 0);
            if (result == LOGIN_NEW)
                setPlayerToNew(p);
            registerPlayerWithID(p, s, from);
        } else {
            printf("invalid password for %s\n", name);
            messageToClient(from, INVALID_LOGIN);
        }
        return "";
    }

    /* everything else needs a logged-in player on this connection */
    if (me == NULL)
        return "";

    if (strcmp(action, PLAYER_INFO_REQUEST) == 0) {
        loadPlayerInfo(me);
        sendPlayerDataToClient(mainGame, me);
    }
    else if (strcmp(action, PLAYER_LOGOUT_REQUEST) == 0) {
        sendLogoutSignalToPlayer(me);
        logoutPlayer(mainGame, me);
    }
    else if (strcmp(action, PLAYER_LOGIN_MAP_REQUEST) == 0) {
        int sec = computeMapDataSection(*(me->absX), *(me->absY));
        char mapStringSend[MAP_DATA_LEN + 3];
        getMapStringForChunk(sec, mapStringSend);
        sendMapToPlayer(mainGame, me, 5, mapStringSend);
        fetchPlayersInMapSection(mainGame, me);
        for (int i = 0; i < *(mainGame->nextNPCId); i++) { //TODO: change this to hashing
            if (mainGame->npcs[i] != NULL) {
                int sec2 = computeMapDataSection(npcX(mainGame->npcs[i]), npcY(mainGame->npcs[i]));
                actionToPlayersInMapSection(mainGame, sec2, alertPlayerOfNpc, NULL, mainGame->npcs[i]);
            }
        }
    }
    else if (strcmp(action, PLAYER_MOVEMENT_REQUEST) == 0) {
        if (n < 5)
            return "";
        int x = (int)strtol(words[3], NULL, 10);
        int y = (int)strtol(words[4], NULL, 10);
        int dx = abs(x - *(me->absX));
        int dy = abs(y - *(me->absY));
        if (x < 0 || y < 0 || x >= WORLD_MAX_COORD || y >= WORLD_MAX_COORD || dx + dy != 1)
            return "";                              /* only single steps inside the world */
        if (tileWalkable(getTileAt(x, y))) {
            int oldX = *(me->absX);
            int oldY = *(me->absY);
            *(me->lastX) = oldX;
            *(me->lastY) = oldY;
            setPlayerCoords(me, x, y);
            sendPlayerCoordinatesToClient(mainGame, me);
            int sec = computeMapDataSection(x, y);
            int oldsec = computeMapDataSection(oldX, oldY);
            if (sec != oldsec)
                removePlayerFromMapSection(mainGame, me, oldsec, 0);
        }
    }
    else if (strcmp(action, SEND_PUBLIC_CHAT) == 0) {
        if (n < 4 || strlen(words[3]) > CHAT_MAX_LEN)
            return "";
        int sec = computeMapDataSection(*(me->absX), *(me->absY));
        actionToPlayersInMapSection(mainGame, sec, sendPublicChatOfPlayerTo, me, words[3]);
    }
    else if (strcmp(action, SEND_MAP_EDIT) == 0) {
        if (n < 5)
            return "";
        if (!isAdmin(me->playerName)) {
            printf("map edit refused for %s (not in GAME_ADMINS)\n", me->playerName);
            return "";
        }
        int section = (int)strtol(words[3], NULL, 10);
        if (section <= 0 || strlen(words[4]) != MAP_DATA_LEN)
            return "";
        saveMapdata(section, words[4]);
        printf("%s saved map file for %d\n", me->playerName, section);
    }
    return "";
}

void registerPlayer(int fd, int id, Player* p) {
    /*printf("register player\n");
    char* buildTxt = malloc(sizeof(char)*25);
    strcpy(buildTxt,REGISTER_PLAYER_WITH_ID);
    strcat(buildTxt,SPLIT);
    char idbuf[3];
    sprintf(idbuf,"%d",id);
    strcat(buildTxt,idbuf);
    messageToClient(fd,buildTxt);
    free(buildTxt);*/
}




/*


t=0

if (strcmp(token,LOGIN_REQUEST)==0) {
    printf("trying to login\n");
    logReq=1;
}
else if (strcmp(token,REQUEST_FOR_PLAYER_DATA)==0) {
printf("got info request. sending it...\n");
sendPlayerDataToClient(getPlayer_fd(mainGame,from));
return "";
}
else if (strcmp(token,PLAYER_MOVEMENT_REQUEST)==0) {
printf("got a movement request\n");
updatePosReq=1;
}
else {
printf("unsupported command in packet\n");
}



t=1

if (logReq) {
    strcpy(name,token);
    printf("username is:%s\n",token);
}
else if (updatePosReq) {
    x = strtol(token,NULL,10);
}



t=2
if (logReq) {
    strcpy(pass,token);
    printf("password is:%s\n",token);
}
else if (updatePosReq) {
    y = strtol(token,NULL,10);
    setPlayerCoords(getPlayer_fd(mainGame,from),x,y);

}

*/
