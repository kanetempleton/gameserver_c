#include "cmd.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../server.h"
#include "../../util/HashMap.h"

CMD * newCMD() {
    return (CMD*)malloc(sizeof(CMD));
}
void initCMD(CMD * me, Server * s) {
    me->linked = malloc(sizeof(Server));
    me->linked = s;
}
void deleteCMD(CMD * me) {
    free(me->linked);
    free(me);
}

void processCommand(CMD * me, char buf[]) {
    char *token;
    token=strtok(buf," ");
    int t=0;
    int msgToC = 0;
    while( token != NULL ) {
        //while (strcmp(check,input) != 0)
        if (t==0) {
            if (strcmp("talk",token) == 0) {

            }
            else if (strcmp("mapplayers",token)==0) {
                printMap(mainGame->playersByMapSection);
            }
            else if (strcmp("npcs",token)==0) {
                for (int i=0; i<*(mainGame->nextNPCId); i++) {
                    if (mainGame->npcs[i]!=NULL)
                        printNPC(mainGame->npcs[i]);
                }
            }
            else {
                printf("invalid command\n");
            }

        }
        if (t>=1) {

        }
        token = strtok(NULL, " ");
        t++;
    }
    if (msgToC)
        messageToClient(4,buf);
    msgToC=0;
}

void * listenForCommands(void * arg) {
    CMD * me = (CMD*)arg;
    char buf[256];
    while (1) {
        if (fgets(buf,256,stdin) == NULL) {
            //no terminal attached (e.g. running as a systemd service): stop
            //listening instead of spinning on end-of-file forever
            printf("[cmd] stdin closed; console commands disabled\n");
            return NULL;
        }
        buf[strcspn(buf,"\n")] = '\0';
        if (buf[0] == '\0')
            continue;
        printf("input: '%s'\n",buf);
        processCommand(me,buf);
        //messageToClient(me->linked,4,buf);
    }
    return NULL;
}
