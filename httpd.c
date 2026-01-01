/**
 *  --> ANATOMY OF HTTP PROTOCOL
 *
 * The start-line, its the first row of message:
 *   it specifies:
 *    - METHOD (GET, POST .. )
 *    - VERSION (HTTP/1.1 , HTTP/2 ecc.)
 *   in case of response it specifies the status code
 *
 * We have header fields, there are a series of line folliwing the start line
 * example Host: www.example.com
 *
 * */
#define _POSIX_C_SOURCE 200809L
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

#define LISTENADDR "0.0.0.0"
#define MAX_REQUEST_SIZE 4096
#define MAX_HEADERS 32
#define MAX_URL_SIZE 2048

/*represents key:value headers*/
struct sHttpHeader {
  char key[128];
  char value[512];
};

/*represents parsed http request*/
struct sHttpRequest {
  char method[8];
  char version[8];
  char url[MAX_URL_SIZE];
  char *body;
  struct sHttpHeader headers[MAX_HEADERS];
  int header_count;
};

/* return -1 on error, or it returns a socket file descriptor on success */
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

  if (bind(s, (struct sockaddr *)&srv, sizeof(srv))) {
    perror("bind error()");
    close(s);
    return -1;
  }

  if (listen(s, 5)) {
    /*simultaneously or awaiting connection */
    close(s);
    perror("listen() error");
    return -1;
  }

  return s;
}

/*
 *  Read HTTP Request.
 *    -1 for fail.
 *     0 for client disconnection.
 *    > 0 number of bytes received on success,
 */
int read_http_request(int c, char *buffer, int buffer_size) {
  int bytes_received = recv(c, buffer, buffer_size - 1, 0);

  if (bytes_received < 0) {
    perror("rev error");
    close(c); /* close connection client */
    return -1;
  }

  if (bytes_received == 0) {
    printf("client disconnected");
    close(c);
    return 0;
  }

  if (bytes_received >= MAX_REQUEST_SIZE) {
    perror("buffer overflow");
    close(c);
    return -1;
  }

  return bytes_received;
}

/* parse a http request returns -1 on error, 0 on success*/
int parse_http_request(struct sHttpRequest *request, char *buffer) {
  char *token;
  /* extract body if exists */
  char *body = strstr(
      buffer,
      "\r\n\r\n"); // find immediately body because strtok will destroys string
  if (body != NULL)
    request->body = body + 4;

  /* extract method */
  token = strtok(buffer, " ");
  if (token != NULL) {
    strncpy(request->method, token,
            sizeof(request->method) -
                1); // minus 1 , because we need a space for insert \0 at end
    request->method[sizeof(request->method) - 1] = '\0';
  } else {
    fprintf(stderr, "%s\n", "http method not found");
    return -1;
  }

  /*extract url */
  token = strtok(
      NULL,
      " "); // if we pass NULL a strtok, we say to it to continue on same string
  if (token != NULL) {
    strncpy(request->url, token,
            sizeof(request->url) -
                1); //-1 , because we need a space for insert \0 at end
    request->url[sizeof(request->url) - 1] = '\0';
  } else {
    fprintf(stderr, "%s\n", "url not found");
    return -1;
  }

  request->header_count = 0;
  token = strtok(NULL, "\r\n");
  if (token != NULL) {
    strncpy(request->version, token, sizeof(request->version) - 1);
    request->version[sizeof(request->version) - 1] = '\0';
  }

  /*extract headers */
  while (request->header_count < MAX_HEADERS &&
         (token = strtok(NULL, "\r\n")) != NULL) {
    /* no more tokens to read */
    if (strlen(token) == 0)
      break;

    char *colon = strchr(token, ':');

    if (colon != NULL) {

      /* length key of header */
      int key_len = colon - token;

      /*max length of security */
      int max_key_size =
          sizeof(request->headers[request->header_count].key) - 1;

      /*we check if the max size of the key is acceptable in our struct */
      if (key_len > max_key_size)
        key_len = max_key_size;

      /*copy header key in our struct */
      memcpy(request->headers[request->header_count].key, token, key_len);
      request->headers[request->header_count].key[key_len] = '\0';

      /* value of position of header */
      char *header_pos = colon + 1;

      /*read reamining string */
      while (header_pos && isspace(*header_pos)) {
        header_pos++;
      }

      /*copy header value in our struct */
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

/*send when a url isn't found*/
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

/*This convert the url-coded path to a readble path for searching html files
 * Example %20 is a space
 * */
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

char *find_and_replace(char *src, char *search, char *replace) {
  if (!src || !search || !replace)
    return NULL;

  if (strcmp(src, "") == 0)
    return strdup(src);

  int count = 0;
  char *tmp = src;

  /*count the occurences */
  printf("%s | %s", search, tmp);

  while (strstr(tmp, search) != NULL) {
    count++;
    tmp += strlen(search); // go to next occurence
  }

  printf("DEBUG OCC %d", count);

  if (count == 0)
    return strdup(src);

  /*calculate the new string */
  int search_len = strlen(search);
  int replace_len = strlen(replace);
  /*orginal length, differences of replaced string and the old searched string
   * and null terminator */
  int new_len = strlen(src) + (count * (replace_len - search_len)) + 1;

  /*new string components */
  char *result = xmalloc(new_len);

  char *p_res = result; /*pointer to write in the new str */
  char *p_src = src;
  char *next_occ; /*pointer to next occurences */

  while ((next_occ = strstr(p_src, search))) {
    /*we copy the part before the occ */
    int len_segment = next_occ - p_src;
    memcpy(p_res, p_src, len_segment);
    p_res += len_segment;

    /*replace */
    memcpy(p_res, replace, replace_len);
    p_res += replace_len;

    /* update the src for the next search */
    p_src = next_occ + search_len;
  }
  strcpy(p_res, p_src);

  return result;
}

/* verify bytes received and start read_http_request  */
void cli_conn(int c) {
  /*add a timeout for evict that a proccess could be blocked for a long time */
  struct timeval timeout;
  timeout.tv_sec = 5;
  timeout.tv_usec = 0;
  setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout,
             sizeof(timeout));
  char buffer[MAX_REQUEST_SIZE];
  struct sHttpRequest request;
  char decoded_url[MAX_URL_SIZE];

  /*read request */
  int bytes_received =
      read_http_request(c, buffer, sizeof(buffer) - 1); /*MINUS -1 for \0 */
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

  /*Anti-Path Traversal */
  if (strstr(request.url, "..")) {
    send_404(c);
    return;
  }
  if (strstr(decoded_url, "..")) {
    send_404(c);
    return;
  }

  /* handle-response */
  if (strcmp(request.method, "GET") == 0 && strcmp(request.url, "/") == 0) {
    FILE *fp = fopen("index.html", "rb");

    if (fp == NULL) {
      fprintf(stderr, "not found index.html");
      send_404(c);
      return;
    }

    /* we go end of file for read position (position = dimensions) */
    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    /*creating and set content in buffer */
    char *file_content = xmalloc(file_size + 1);
    fread(file_content, 1, file_size, fp);
    file_content[file_size] = '\0';
    fclose(fp);

    // dynamic scan for generate the link list, reading the folder "posts"
    DIR *dr = opendir("posts");
    /*Vector where all post links are stored */
    Vector *temp_links = vector_create();

    if (dr != NULL) {
      struct dirent *de;

      while ((de = readdir(dr)) != NULL) {
        if (strstr(de->d_name, ".html")) {
          char buffer[2048];
          sprintf(buffer,
                  "<li class=\"card-post\"><a href=\"/posts/%s\" "
                  "target=\"_blank\">#%s</a></li>",
                  de->d_name, de->d_name);
          /*save a copy of buffer because the reference of buffer will be
           * destroyed after while-loop */
          vector_push(temp_links, strdup(buffer));
        }
      }
      closedir(dr);
    }

    char *links = NULL;
    /*calculate the length of the links */
    int total_len = 0;
    for (size_t i = 0; i < temp_links->size; i++) {
      char *item = (char *)vector_get(temp_links, i);
      total_len += strlen(item);
    }
    links = xmalloc(total_len + 1);
    links[0] = '\0'; // initialize for strcat

    for (size_t i = 0; i < temp_links->size; i++) {
      char *item = (char *)vector_get(temp_links, i);
      strcat(links, item);
    }

    /*Injection of {{BLOG_POSTS_PLACEHOLDER}} WITH THE LINKS */
    char *placeholder = "{{BLOG_POSTS_PLACEHOLDER}}";
    char *final_home = NULL;

    if (strstr(file_content, placeholder)) {
      printf("Find %s placeholder", placeholder);
      final_home = find_and_replace(file_content, placeholder, links);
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

    free(links);
    free(file_content);
    free(final_home);
    v_destroy(temp_links, free);
  } else if (strncmp(request.url, "/posts/", 7) == 0) {

    char path[MAX_URL_SIZE + 2];
    snprintf(path, sizeof(path), ".%s", decoded_url);

    printf("Requested file: [%s]\n", path);

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
      perror("Error fopen");
      send_404(c);
      return;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
      perror("ERRORE fseek (END)");
      fclose(fp);
      return;
    }

    long f_size = ftell(fp);
    /*return cursor at init of file */

    rewind(fp);

    char *content = xmalloc(f_size + 1);
    if (content) {
      size_t bytes_read = fread(content, 1, f_size, fp);

      if (bytes_read == (size_t)f_size) {
        char header[512];
        sprintf(header,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: "
                "%ld\r\n\r\n",
                f_size);
        send(c, header, strlen(header), 0);
        send(c, content, f_size, 0);
      }
      free(content);
    }

    fclose(fp);

  } else {
    send_404(c);
  }
}

/*returns 0 on error or retuyrn the new client's network*/
int cli_accept(int s) {
  int c;
  struct sockaddr_in cli;
  socklen_t addrlen = sizeof(cli);
  memset(&cli, 0, sizeof(cli));

  /* takes three param. the socket descriptor, the client, the size of address
   */
  c = accept(s, (struct sockaddr *)&cli, &addrlen);
  if (c < 0) {
    return 0;
  }
  return c;
}

int main(int argc, char *argv[]) {
  int s, c; /* file descriptors */
  char *port;
  /* start a program without argument */
  if (argc < 2) {
    fprintf(stderr, "Usage %s <listening port>\n", argv[0]);
    return -1;
  } else {
    port = argv[1];
  }

  s = srv_init(atoi(port)); /*CONVERT TO INT */
  if (s == -1) {
    fprintf(stderr, "%s\n", "accept() error");
    return -1;
  }
  printf("(httpd) Listening on %s:%s\n", LISTENADDR, port);
  /* clean child processes */
  signal(SIGCHLD, SIG_IGN);
  while (1) {
    c = cli_accept(s);
    if (!c) {
      fprintf(stderr, "%s\n", "Error accepin");
      continue;
    }
    printf("Incoming connection \n");

    /*
     * creates a separate process for each client that connect
     *  for the main procceses process: return the new process id
     *  for the new process: return 0*
     * The if handle the child process and the else handle the parent process.
     * That means if the first block is ture execute cli_conn and the child
     * handles the communication with the client (read , write etc.. )  */

    if (!fork()) {
      // the child closes listen socket, because he received a new connection
      // request.
      close(s);
      cli_conn(c); /*server id, client id */
      // close and kill the child
      close(c);
      exit(0);
    } else {
      close(c);
      continue; // go for the next listen
    }
  }

  return 0;
}

