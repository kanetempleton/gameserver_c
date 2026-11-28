#include <stdio.h>
#include <string.h>   //strlen
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>   //close
#include <arpa/inet.h>    //close
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/time.h> //FD_SET, FD_ISSET, FD_ZERO macros
#include <sys/mman.h>
#include "server.h"
#include "communication/ReplyHandler.h"
#include "../game/game.h"
#include "communication/Codes.h"
#include "../util/text.h"
#include <pthread.h>

pthread_mutex_t serverLock;
Game* mainGame;



char* sendText; //i feel like i shouldn't declare these here
int sendTextTo;
int broadcastTextFlag;
char* broadcastText;
int dontBroadcastTo;
int kick;


Server * newServer() {
    return (Server *) malloc(sizeof(Server));
    //return (Server *)mmap(0,sizeof(Server),PROT_READ|PROT_WRITE, MAP_ANONYMOUS,-1,0);
}


void initServer(Server * me, int maxclients) {
    pthread_mutex_init(&serverLock,NULL);
    mainGame = newGame();
    initGame(mainGame);
    sendText = malloc(sizeof(char)*1024);
    broadcastText = malloc(sizeof(char)*1024);
    kick=-1;
    broadcastTextFlag = 0;
    dontBroadcastTo = -1;
}


void deleteServer(Server * me) {
    deleteGame(mainGame);
}


/* Every message to a client ends with a '\0' so the client can split them
 * apart even when several arrive in one read (TCP, and the website's
 * WebSocket relay, both merge and split data freely). */
void messageToClient(int id, char * m) {
    pthread_mutex_lock(&serverLock);
    sendTextTo = id;
    if (send(id, m, strlen(m) + 1, MSG_NOSIGNAL) < 0)
        perror("send");
    printf("sent <%s>\n",logSnippet(m));
    pthread_mutex_unlock(&serverLock);
}


char * getUsername(Server* s, int fd) {
    return ""; //unfinished
}

void messageToAll(char* m, int ds) {
    strcpy(broadcastText,m);
    broadcastTextFlag = 1;
    if (ds!=-1)
        dontBroadcastTo=ds;
}


/* ------------------------------------------------------------------------
 * Network loop
 *
 * Clients send '\0'-terminated messages (the original client padded each one
 * to 1024 bytes with zeros, which also works: the padding is just empty
 * messages). Bytes are collected per client and each complete message is
 * handed to getReply().
 * ---------------------------------------------------------------------- */

#define MAX_CLIENTS 30
#define CLIENT_BUFFER 4096

typedef struct {
    int fd;
    char buf[CLIENT_BUFFER];
    int len;
} ClientConn;

static ClientConn clients[MAX_CLIENTS];

static void dropClient(ClientConn* c) {
    lockGame();
    Player* ppp = getPlayer_fd(mainGame, c->fd);
    if (ppp != NULL) {
        printf("player was %s with id %d\n", ppp->playerName, *ppp->playerId);
        removePlayer(mainGame, *ppp->playerId);
    }
    unlockGame();
    close(c->fd);
    c->fd = 0;
    c->len = 0;
}

/* Hands every complete message in c->buf to getReply. Returns -1 if the
 * client should be disconnected. */
static int processClientBuffer(Server* me, ClientConn* c) {
    int start = 0;
    for (int i = 0; i < c->len; i++) {
        if (c->buf[i] != '\0')
            continue;
        char* msg = c->buf + start;
        start = i + 1;
        if (*msg == '\0')
            continue;                       /* padding / empty message */
        printf("<newmsg>%s</newmsg>\n", logSnippet(msg));
        lockGame();
        char* repl = getReply(me, c->fd, msg);
        unlockGame();
        if (strcmp(repl, BAD_PACKET) == 0) {
            printf("bad packet from fd %d, removing client\n", c->fd);
            return -1;
        }
        if (strlen(repl) > 0)
            send(c->fd, repl, strlen(repl) + 1, MSG_NOSIGNAL);
    }
    if (start > 0) {                        /* keep any partial message */
        memmove(c->buf, c->buf + start, c->len - start);
        c->len -= start;
    }
    if (c->len >= CLIENT_BUFFER - 1) {      /* a message with no end in sight */
        printf("message too long from fd %d, removing client\n", c->fd);
        return -1;
    }
    return 0;
}

static in_addr_t bindAddress(void) {
    const char* addr = getenv("GAME_BIND");
    if (addr == NULL || *addr == '\0')
        addr = "127.0.0.1";                 /* only the website's relay connects */
    in_addr_t a = inet_addr(addr);
    if (a == INADDR_NONE) {
        printf("GAME_BIND '%s' is not an IPv4 address; using 127.0.0.1\n", addr);
        a = inet_addr("127.0.0.1");
    }
    return a;
}

static int bindPort(void) {
    const char* p = getenv("GAME_PORT");
    int port = p ? atoi(p) : 0;
    return (port > 0 && port < 65536) ? port : PORT;
}

void * startServer(void * arg) {
    printf("startServer called\n");
    Server * me = (Server *)arg;
    struct sockaddr_in address;
    int opt = 1;
    int master_socket;
    socklen_t addrlen;

    pthread_t gameThread; //create game thread
    pthread_create(&gameThread,NULL,&runGame,(void*)mainGame);

    memset(clients, 0, sizeof(clients));

    if ((master_socket = socket(AF_INET,SOCK_STREAM,0)) < 0) {
        perror("socket failed.");
        exit(EXIT_FAILURE);
    }
    if (setsockopt(master_socket,SOL_SOCKET,SO_REUSEADDR,(char *)&opt,sizeof(opt))<0) {
        perror("setsockopt failed.");
        exit(EXIT_FAILURE);
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = bindAddress();
    address.sin_port = htons(bindPort());

    if (bind(master_socket,(struct sockaddr*)&address,sizeof(address))<0) {
        perror("bind failed.");
        exit(EXIT_FAILURE);
    }
    if (listen(master_socket,16)<0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }
    printf("Waiting for connections on %s:%d...\n", inet_ntoa(address.sin_addr), ntohs(address.sin_port));

    while (1) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(master_socket,&readfds);
        int max_sd = master_socket;
        for (int i=0; i<MAX_CLIENTS; i++) {
            if (clients[i].fd > 0) {
                FD_SET(clients[i].fd,&readfds);
                if (clients[i].fd > max_sd)
                    max_sd = clients[i].fd;
            }
        }

        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 50000;                 /* wake up at least 20x a second */
        int activity = select(max_sd+1,&readfds,NULL,NULL,&tv);
        if (activity < 0) {
            if (errno != EINTR)
                perror("select");
            continue;
        }
        if (activity == 0)
            continue;

        if (FD_ISSET(master_socket,&readfds)) { //incoming connection
            addrlen = sizeof(address);
            int new_socket = accept(master_socket,(struct sockaddr *)&address,&addrlen);
            if (new_socket < 0) {
                perror("accept");
            } else {
                printf("New connection , socket fd is %d , ip is : %s , port : %d\n", new_socket, inet_ntoa(address.sin_addr), ntohs(address.sin_port));
                int placed = 0;
                for (int i=0; i<MAX_CLIENTS; i++) {
                    if (clients[i].fd == 0) {
                        clients[i].fd = new_socket;
                        clients[i].len = 0;
                        printf("Adding to list of sockets as %d\n",i);
                        placed = 1;
                        break;
                    }
                }
                if (!placed) {
                    printf("server full, refusing connection\n");
                    close(new_socket);
                }
            }
        }

        for (int i=0; i<MAX_CLIENTS; i++) {
            ClientConn* c = &clients[i];
            if (c->fd <= 0 || !FD_ISSET(c->fd,&readfds))
                continue;
            int room = CLIENT_BUFFER - 1 - c->len;
            int valread = recv(c->fd, c->buf + c->len, room, 0);
            if (valread <= 0) {             //disconnection (or error)
                printf("Host disconnected , fd %d\n", c->fd);
                dropClient(c);
                continue;
            }
            c->len += valread;
            if (processClientBuffer(me, c) != 0)
                dropClient(c);
        }
    }
    return NULL;
}
