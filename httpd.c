/**
 * --> ANATOMY OF THE HTTP PROTOCOL
 *
 * The start-line is the first row of the message.
 * It specifies:
 * - METHOD (GET, POST, etc.)
 * - VERSION (HTTP/1.1, HTTP/2, etc.)
 * In case of a response, it specifies the status code.
 *
 * We have header fields, a series of lines following the start-line.
 * Example: Host: www.example.com
 *
 */
#define _XOPEN_SOURCE 700
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include "utils/memory.h"
#include "vector/vector.h"
#include "strutils/strutils.h"

/* ========================================================================= */
/* CONSTANTS                                                         */
/* ========================================================================= */
#define LISTENADDR "0.0.0.0"
#define MAX_REQUEST_SIZE 4096
#define MAX_HEADERS 32
#define MAX_URL_SIZE 2048

/* ========================================================================= */
/* DATA STRUCTURES                                */
/* ========================================================================= */

/* Represents key:value headers */
struct sHttpHeader {
    char key[128];
    char value[512];
};

/* Represents a parsed HTTP request */
struct sHttpRequest {
    char method[8];
    char version[8];
    char url[MAX_URL_SIZE];
    char *body;
    struct sHttpHeader headers[MAX_HEADERS];
    int header_count;
};

/* ========================================================================= */
/* NETWORK CORE                                     */
/* ========================================================================= */

/* Return -1 on error; otherwise, return a socket file descriptor on success */
int srv_init(int portno) {
    int s;
    struct sockaddr_in srv;
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        perror("socket error()");
        return -1;
    }
    srv.sin_family = AF_INET;
    srv.sin_addr.s_addr = inet_addr(LISTENADDR);
    srv.sin_port = htons(portno);

    /* This option resolves the 60s wait after a server crash or reboot */
    int opt = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    if (bind(s, (struct sockaddr *)&srv, sizeof(srv))) {
        perror("bind error()");
        close(s);
        return -1;
    }

    if (listen(s, 5)) {
        /* Simultaneous or awaiting connections */
        close(s);
        perror("listen() error");
        return -1;
    }

    return s;
}

/* Returns 0 on error; otherwise, returns the new client's socket descriptor */
int cli_accept(int s) {
    int c;
    struct sockaddr_in cli;
    socklen_t addrlen = sizeof(cli);
    memset(&cli, 0, sizeof(cli));

    /* Takes three params: the socket descriptor, the client, and the address size */
    c = accept(s, (struct sockaddr *)&cli, &addrlen);
    if (c < 0) {
        return 0;
    }
    return c;
}

/* ========================================================================= */
/* HTTP PARSING & I/O                                */
/* ========================================================================= */

/*
 * Read HTTP Request.
 * -1 for failure.
 * 0 for client disconnection.
 * > 0 number of bytes received on success.
 */
int read_http_request(int c, char *buffer, int buffer_size) {
    int bytes_received = 0;
    int total_bytes = 0;
    /*
     * A TCP/IP sock isn't a unique block, but a stream, so we read as long as:
     *   - We have space in buffer_size
     *   - We found \r\n\r\n
     * */
    while(total_bytes < buffer_size - 1){ 
        bytes_received = recv(c, buffer + total_bytes, buffer_size - 1 - total_bytes, 0);

        if (bytes_received < 0) {
            perror("recv error");
            close(c); /* Close the client connection */
            return -1;
        }

        if (bytes_received == 0) {
            printf("client disconnected");
            close(c);
            return 0;
        }

        total_bytes += bytes_received;
        buffer[total_bytes] = '\0';
        
        /*we found the headers*/
        if (strstr(buffer, "\r\n\r\n")) {
            return total_bytes;
        }
    }

    return bytes_received;
}

/* Parse an HTTP request. Returns -1 on error, 0 on success */
int parse_http_request(struct sHttpRequest *request, char *buffer) {
    char *token;
    char *saveptr;

    /* Extract body if it exists */
    char *body = strstr(
            buffer,
            "\r\n\r\n"); // Find the body immediately because strtok will destroy the string
    if (body != NULL)  request->body = body + 4;

    /* Extract method */
    token = strtok_r(buffer, " ", &saveptr);
    if (token != NULL) {
        strncpy(request->method, token, sizeof(request->method) - 1); // Minus 1, because we need space to insert \0 at the end
        request->method[sizeof(request->method) - 1] = '\0';
    } else {
        fprintf(stderr, "%s\n", "http method not found");
        return -1;
    }

    /* Extract URL */
    token = strtok_r(NULL, " ", &saveptr); // If we pass NULL to strtok, we tell it to continue on the same string
    if (token != NULL) {
        strncpy(request->url, token,
                sizeof(request->url) -
                1); // Minus 1, because we need space to insert \0 at the end
        request->url[sizeof(request->url) - 1] = '\0';
    } else {
        fprintf(stderr, "%s\n", "url not found");
        return -1;
    }

    request->header_count = 0;
    token = strtok_r(NULL, "\r\n", &saveptr);
    if (token != NULL) {
        strncpy(request->version, token, sizeof(request->version) - 1);
        request->version[sizeof(request->version) - 1] = '\0';
    }

    /* Extract headers */
    while (request->header_count < MAX_HEADERS &&
           (token = strtok_r(NULL, "\r\n", &saveptr)) != NULL) {
        /* No more tokens to read */
        if (strlen(token) == 0)
            break;

        char *colon = strchr(token, ':');

        if (colon != NULL) {

            /* Header key length */
            int key_len = colon - token;

            /* Max safety length */
            int max_key_size =
                sizeof(request->headers[request->header_count].key) - 1;

            /* Check if the max size of the key is acceptable in our struct */
            if (key_len > max_key_size)
                key_len = max_key_size;

            /* Copy header key into our struct */
            memcpy(request->headers[request->header_count].key, token, key_len);
            request->headers[request->header_count].key[key_len] = '\0';

            /* Pointer to the header value */
            char *header_pos = colon + 1;

            /* Read the remaining string */
            while (header_pos && isspace(*header_pos)) {
                header_pos++;
            }

            /* Copy header value into our struct */
            snprintf(request->headers[request->header_count].value,
                     sizeof(request->headers[request->header_count].value), "%s",
                     header_pos);
            request->header_count++;
        }
    }

    return 0;
}

void print_http_request(struct sHttpRequest *request) {
    printf("----- HTTP REQUEST ----- \n");
    printf("%s ", request->method);
    printf("%s ", request->url);
    printf("%s\n", request->version);
    for (int i = 0; i < request->header_count; i++) {
        printf("  %s : %s\n", request->headers[i].key, request->headers[i].value);
    }

    if (request->body != NULL) {
        printf("%s\n", request->body);
    }
    printf("-------------------------\n");
}

/* ========================================================================= */
/* HTTP RESPONSES & UTILS                              */
/* ========================================================================= */

/* Send when a URL isn't found */
void send_404(int c) {
    char response_buffer[2048];
    char *body = "<html><body><h1>URL not found!</h1></body></html>";

    snprintf(response_buffer, sizeof(response_buffer),
            "HTTP/1.1 404 NOT FOUND \r\n"
            "Content-Type: text/html\r\n"
            "Content-Length: %ld \r\n"
            "\r\n"
            "%s",
            strlen(body), body);

    send(c, response_buffer, strlen(response_buffer), 0);
}

/*
 * This converts the URL-encoded path to a readable path for searching HTML files.
 * Example: %20 is a space.
 */
void url_decode(char *dst, const char *src) {
    char a, b;
    while (*src) {
        if ((*src == '%') && ((a = src[1]) && (b = src[2])) &&
                (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a')
                a -= 'a' - 'A';
            if (a >= 'A')
                a -= ('A' - 10);
            else
                a -= '0';
            if (b >= 'a')
                b -= 'a' - 'A';
            if (b >= 'A')
                b -= ('A' - 10);
            else
                b -= '0';
            *dst++ = 16 * a + b;
            src += 3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

/* ========================================================================= */
/* CLIENT HANDLER (APP LOGIC)                           */
/* ========================================================================= */

/*
 * Verify bytes received and start read_http_request.
 * We handle two requests:
 * - (/) index.html: Loaded into memory because we need to perform a find and replace.
 * - (/posts): Dynamically handled and not loaded into memory because we don't
 * need to pre-process the HTML files; the files are streamed directly from disk to socket.
 * */
void cli_conn(int c) {
    FILE *fp = NULL;
    char *file_content = NULL;
    char *final_home = NULL;
    char *links = NULL;
    Vector *temp_links = NULL;
    DIR *dr = NULL;
    
    /* Add a timeout to prevent a process from being blocked for a long time */
    struct timeval timeout;
    timeout.tv_sec = 5;
    timeout.tv_usec = 0;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout,
            sizeof(timeout));
    char buffer[MAX_REQUEST_SIZE];
    struct sHttpRequest request;
    char decoded_url[MAX_URL_SIZE];

    /* Read request */
    int bytes_received = read_http_request(c, buffer, sizeof(buffer) - 1); /* Minus 1 for \0 */
    if (bytes_received == -1) {
        _exit(1);
    } else if (bytes_received == 0) {
        _exit(0);
    }

    buffer[bytes_received] = '\0';
    int parse_result = parse_http_request(&request, buffer);
    if (parse_result == -1) {
        _exit(1);
    }

    print_http_request(&request);
    url_decode(decoded_url, request.url);

    /* Handle response */
    if (strcmp(request.method, "GET") == 0 && strcmp(request.url, "/") == 0) {
        fp = fopen("index.html", "rb");

        if (fp == NULL) {
            fprintf(stderr, "not found index.html");
            send_404(c);
            goto cleanup;
        }

        /* Move to the end of the file to read the position (position = file size) */
        fseek(fp, 0, SEEK_END);
        long file_size = ftell(fp);
        fseek(fp, 0, SEEK_SET);

        /* Creating and setting content in the buffer */
        file_content = xmalloc(file_size + 1);
        fread(file_content, 1, file_size, fp);
        file_content[file_size] = '\0';
        fclose(fp);
        fp = NULL;

        /* Dynamic scan to generate the link list, reading the folder "posts" */
        dr = opendir("posts");
        /* Vector where all post links are stored */
        temp_links = vector_create();

        if (dr != NULL) {
            struct dirent *de;

            while ((de = readdir(dr)) != NULL) {
                if (strstr(de->d_name, ".html")) {
                    char buffer[2048];
                    sprintf(buffer,
                            "<li class=\"card-post\"><a href=\"/posts/%s\" "
                            "target=\"_blank\">#%s</a></li>",
                            de->d_name, de->d_name);
                    /* Save a copy of the buffer because the buffer reference will be
                     * destroyed after the while-loop */
                    vector_push(temp_links, strdup(buffer));
                }
            }
            closedir(dr);
            dr = NULL;
        }

        links = NULL;
        /* Calculate the length of the links */
        int total_len = 0;
        for (size_t i = 0; i < temp_links->size; i++) {
            char *item = (char *)vector_get(temp_links, i);
            total_len += strlen(item);
        }
        links = xmalloc(total_len + 1);
        links[0] = '\0'; // Initialize for strcat

        for (size_t i = 0; i < temp_links->size; i++) {
            char *item = (char *)vector_get(temp_links, i);
            strcat(links, item);
        }

        /* Injection of {{BLOG_POSTS_PLACEHOLDER}} with the links */
        char *placeholder = "{{BLOG_POSTS_PLACEHOLDER}}";


        if (strstr(file_content, placeholder)) {
            printf("Find %s placeholder", placeholder);
            final_home = find_and_replace(file_content, placeholder, links);
            printf("%s",final_home);
        } else {
            final_home = strdup(file_content);
        }

        char response_header[512];
        sprintf(response_header,
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html\r\n"
                "Content-Length: %ld\r\n"
                "\r\n",
                (long)strlen(final_home));
        send(c, response_header, strlen(response_header), 0);
        send(c, final_home, strlen(final_home), 0);
    } else if (strncmp(request.url, "/posts/", 7) == 0) {
        /* SECURITY: Path Traversal Protection.
         * We don't sanitize the input string (useless against symlinks or race conditions).
         * Instead, we ask the Kernel for the absolute truth: the canonical path. */
        char *base = realpath("./posts", NULL);
        char requested[MAX_URL_SIZE + 16];
        snprintf(requested, sizeof(requested), ".%s", decoded_url);
        char *resolved = realpath(requested, NULL);

        /* If the resolved path does not strictly start with our base path, it is an attack or an error. */
        int unsafe = 1;
        if (base && resolved && strncmp(resolved, base, strlen(base)) == 0) {
            /* Edge case fix: prevent "/posts_secret" from matching "/posts" prefix.
             * We ensure the next char is either end-of-string or a directory separator. */
            char next = resolved[strlen(base)];
            if (next == '/' || next == '\0') unsafe = 0;
        }

        if (unsafe) {
            if (base) free(base);
            if (resolved) free(resolved);
            send_404(c);
            goto cleanup;
        }

        fp = fopen(resolved, "rb");
        
        free(base);
        free(resolved);

        if (fp == NULL) {
            perror("Error fopen");
            send_404(c);
            goto cleanup;
        }
        /* Size for content-length */
        if (fseek(fp, 0, SEEK_END) != 0) {
            perror("fseek error (END)");
            goto cleanup;
        }
        long f_size = ftell(fp);
        /* Return cursor to the beginning of the file */
        rewind(fp);
        /* Send header */
        char header[512];
        int h_len = snprintf(header, sizeof(header),
                             "HTTP/1.1 200 OK\r\n"
                             "Content-Type: text/html\r\n"
                             "Content-Length: %ld\r\n"
                             "Connection: close\r\n\r\n", 
                             f_size);
        send(c, header, h_len, 0);
        
        /* Streaming chunks of 4KB each */
        char buffer[4096];
        size_t bytes_read = 0;
        while((bytes_read = fread(buffer,1,sizeof(buffer),fp)) > 0) {
                if(send(c, buffer, bytes_read, 0) == -1){
                    perror("error during sock streaming");
                    break;
                }
        }

        fclose(fp);
        fp = NULL;
    } else {
        send_404(c);
        goto cleanup;
    }
    
cleanup:
    if (fp) fclose(fp);
    if (dr) closedir(dr);
    if (file_content) free(file_content);
    if (links) free(links);
    if (final_home) free(final_home);
    if (temp_links) v_destroy(temp_links, free);
    
    close(c);    
    exit(0);
}

/* ========================================================================= */
/* MAIN ENTRY POINT                                 */
/* ========================================================================= */

int main(int argc, char *argv[]) {
    int s, c; /* File descriptors */
    char *port;
    /* Start the program without arguments */
    if (argc < 2) {
        fprintf(stderr, "Usage %s <listening port>\n", argv[0]);
        return -1;
    } else {
        port = argv[1];
    }

    s = srv_init(atoi(port)); /* Convert to int */
    if (s == -1) {
        fprintf(stderr, "%s\n", "accept() error");
        return -1;
    }
    printf("(httpd) Listening on %s:%s\n", LISTENADDR, port);
    /* Clean up child processes */
    signal(SIGCHLD, SIG_IGN);
    while (1) {
        c = cli_accept(s);
        if (!c) {
            fprintf(stderr, "%s\n", "Error accepting");
            continue;
        }
        printf("Incoming connection \n");

        /*
         * Creates a separate process for each client that connects.
         * For the main process: returns the new process ID.
         * For the new process: returns 0.
         * The 'if' handles the child process and the 'else' handles the parent process.
         * This means if the first block is true, execute cli_conn, and the child
         * handles the communication with the client (read, write, etc.). */

        if (!fork()) {
            /* The child closes the listening socket because it received a new connection request. */
            close(s);
            cli_conn(c);
            /* Close and kill the child*/
            close(c);
            exit(0);
        } else {
            close(c);
            continue; // Go to the next listen
        }
    }

    return 0;
}
