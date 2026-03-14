#include "http-server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#define MAX_USERNAME 15
#define MAX_MESSAGE 255
#define MAX_REACTION 15
#define MAX_REACTIONS_PER_CHAT 100
#define MAX_CHATS 100000

typedef struct Reaction {
    char username[MAX_USERNAME + 1];
    char message[MAX_REACTION + 1];
} Reaction;

typedef struct Chat {
    int id;
    char timestamp[64];
    char username[MAX_USERNAME + 1];
    char message[MAX_MESSAGE + 1];
    Reaction reactions[MAX_REACTIONS_PER_CHAT];
    int reaction_count;
} Chat;

Chat chats[MAX_CHATS];
int chat_count = 0;

void send_response(int client, int status_code, const char *status_text, const char *body) {
    char header[256];
    int body_len = (int) strlen(body);

    snprintf(header, sizeof(header),
             "HTTP/1.1 %d %s\r\n"
             "Content-Type: text/plain; charset=utf-8\r\n"
             "Content-Length: %d\r\n"
             "\r\n",
             status_code, status_text, body_len);

    write(client, header, strlen(header));
    write(client, body, body_len);
}

void make_timestamp(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", tm_info);
}

int get_param(const char *query, const char *key, char *out, size_t out_size) {
    if (query == NULL || key == NULL || out == NULL || out_size == 0) {
        return 0;
    }

    char pattern[64];
    snprintf(pattern, sizeof(pattern), "%s=", key);

    const char *start = strstr(query, pattern);
    if (start == NULL) {
        return 0;
    }

    start += strlen(pattern);
    const char *end = strchr(start, '&');
    size_t len;

    if (end == NULL) {
        len = strlen(start);
    } else {
        len = (size_t) (end - start);
    }

    if (len >= out_size) {
        len = out_size - 1;
    }

    strncpy(out, start, len);
    out[len] = '\0';
    return 1;
}

char *url_decode(char *str) {
    char *read = str;
    char *write = str;

    while (*read != '\0') {
        if (*read == '%' && read[1] != '\0' && read[2] != '\0') {
            char hex[3];
            hex[0] = read[1];
            hex[1] = read[2];
            hex[2] = '\0';
            *write = (char) strtol(hex, NULL, 16);
            write++;
            read += 3;
        } else {
            *write = *read;
            write++;
            read++;
        }
    }
    *write = '\0';
    return str;
}

Chat *find_chat_by_id(int id) {
    for (int i = 0; i < chat_count; i++) {
        if (chats[i].id == id) {
            return &chats[i];
        }
    }
    return NULL;
}

int add_chat(const char *username, const char *message) {
    if (username == NULL || message == NULL)
        return 1;

    if (strlen(username) == 0 || strlen(message) == 0)
        return 1;

    if (strlen(username) > MAX_USERNAME)
        return 2;

    if (strlen(message) > MAX_MESSAGE)
        return 3;

    if (chat_count >= MAX_CHATS)
        return 4;

    Chat *chat = &chats[chat_count];
    chat->id = chat_count + 1;
    make_timestamp(chat->timestamp, sizeof(chat->timestamp));

    strcpy(chat->username, username);
    strcpy(chat->message, message);
    chat->reaction_count = 0;

    chat_count++;
    return 0;
}

int add_reaction(const char *username, const char *message, int id) {
    if (username == NULL || message == NULL)
        return 1;

    if (strlen(username) == 0 || strlen(message) == 0)
        return 1;

    if (strlen(username) > MAX_USERNAME)
        return 2;

    if (strlen(message) > MAX_REACTION)
        return 3;

    Chat *chat = find_chat_by_id(id);
    if (chat == NULL)
        return 4;

    if (chat->reaction_count >= MAX_REACTIONS_PER_CHAT)
        return 5;

    Reaction *reaction = &chat->reactions[chat->reaction_count];
    strcpy(reaction->username, username);
    strcpy(reaction->message, message);
    chat->reaction_count++;

    return 0;
}

void append_string(char *dest, size_t dest_size, char *src) {
    size_t cur = strlen(dest);
    if (cur >= dest_size - 1) {
        return;
    }

    size_t remain = dest_size - cur - 1;
    strncat(dest, src, remain);
}

void render_chats_to_buffer(char *buffer, size_t size) {
    buffer[0] = '\0';

    char line[1024];

    for (int i = 0; i < chat_count; i++) {
        snprintf(line, sizeof(line), "[#%d %s] %15s: %s\n",
                 chats[i].id,
                 chats[i].timestamp,
                 chats[i].username,
                 chats[i].message);
        append_string(buffer, size, line);

        for (int j = 0; j < chats[i].reaction_count; j++) {
            snprintf(line, sizeof(line), "%37s(%s) %s\n",
                     "",
                     chats[i].reactions[j].username,
                     chats[i].reactions[j].message);
            append_string(buffer, size, line);
        }
    }
}

void respond_with_chats(int client) {
    char body[1024 * 1024];
    render_chats_to_buffer(body, sizeof(body));
    send_response(client, 200, "OK", body);
}

void handle_chats(int client) {
    respond_with_chats(client);
}

void handle_post(const char *path, int client) {
    const char *query = strchr(path, '?');
    if (query == NULL) {
        send_response(client, 400, "Bad Request", "Missing query string");
        return;
    }
    query++;

    char username[MAX_USERNAME + 2];
    char message[MAX_MESSAGE + 2];

    if (!get_param(query, "user", username, sizeof(username)) ||
        !get_param(query, "message", message, sizeof(message))) {
        send_response(client, 400, "Bad Request", "Missing user or message");
        return;
    }

    url_decode(username);
    url_decode(message);

    int result = add_chat(username, message);

    if (result == 0) {
        respond_with_chats(client);
    } else if (result == 2) {
        send_response(client, 400, "Bad Request", "Username too long");
    } else if (result == 3) {
        send_response(client, 400, "Bad Request", "Message too long");
    } else if (result == 4) {
        send_response(client, 500, "Internal Server Error", "Too many chats");
    } else {
        send_response(client, 400, "Bad Request", "Invalid post request");
    }
}

void handle_react(const char *path, int client) {
    const char *query = strchr(path, '?');
    if (query == NULL) {
        send_response(client, 400, "Bad Request", "Missing query string");
        return;
    }
    query++;

    char username[MAX_USERNAME + 2];
    char message[MAX_REACTION + 2];
    char id_str[32];

    if (!get_param(query, "user", username, sizeof(username)) ||
        !get_param(query, "message", message, sizeof(message)) ||
        !get_param(query, "id", id_str, sizeof(id_str))) {
        send_response(client, 400, "Bad Request", "Missing user or message or id");
        return;
    }

    url_decode(username);
    url_decode(message);

    int id = atoi(id_str);
    if (id <= 0) {
        send_response(client, 400, "Bad Request", "Invalid id");
        return;
    }

    int result = add_reaction(username, message, id);

    if (result == 0) {
        respond_with_chats(client);
    } else if (result == 2) {
        send_response(client, 400, "Bad Request", "Username too long");
    } else if (result == 3) {
        send_response(client, 400, "Bad Request", "Reaction too long");
    } else if (result == 4) {
        send_response(client, 400, "Bad Request", "Chat id does not exist");
    } else if (result == 5) {
        send_response(client, 500, "Internal Server Error", "Too many reactions");
    } else {
        send_response(client, 400, "Bad Request", "Invalid react request");
    }
}

void handler(char *request, int client) {
    char method[16];
    char path[2048];

    if (sscanf(request, "%15s %2047s", method, path) != 2) {
        send_response(client, 400, "Bad Request", "Malformed request");
        return;
    }

    if (strcmp(method, "GET") != 0) {
        send_response(client, 405, "Method Not Allowed", "Only GET is supported");
        return;
    }

    if (strncmp(path, "/chats", 6) == 0) {
        handle_chats(client);
    } else if (strncmp(path, "/post", 5) == 0) {
        handle_post(path, client);
    } else if (strncmp(path, "/react", 6) == 0) {
        handle_react(path, client);
    } else {
        send_response(client, 404, "Not Found", "Path not found");
    }
}

int main(int argc, char **argv) {
    int port = atoi(argv[1]);
    start_server(&handler, port);
    return 0;
}
