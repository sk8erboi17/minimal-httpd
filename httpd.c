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
 * We habe also a body (optional), useful for the post for to send the payload
 * */

#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

#define LISTENADDR "127.0.0.1" 
#define MAX_REQUEST_SIZE 2048
#define MAX_HEADERS 32
#define MAX_URL_SIZE 1024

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
int srv_init(int portno){
  int s;
  struct sockaddr_in srv;
  s = socket(AF_INET, SOCK_STREAM, 0);
  if(s < 0) { 
    perror("socket error()");
    return -1;
  }
  srv.sin_family = AF_INET;
  srv.sin_addr.s_addr = inet_addr(LISTENADDR);
  srv.sin_port = htons(portno);
  
  if (bind(s, (struct sockaddr *) &srv , sizeof(srv))) {
    perror("bind error()");
    close(s);
    return -1;
  }

  if(listen(s, 5)){ /*simultaneously or awaiting connection*/
    close(s);
    perror("listen() error");
    return -1;
  }
  
  return s;
}

/* read http request
 * Return values:
 *   -1 for fail 
 *    0 for client discconection
 *    >0 number of bytes received on success
 * */
int read_http_request(int c,char *buffer, int buffer_size) { 
  int bytes_received = recv(c, buffer, buffer_size - 1, 0);

  if(bytes_received <  0) {
    perror("rev error");
    close(c); /* close connection client */
    return -1;
  }

  if(bytes_received == 0) {
    printf("client disconnected");
    close(c);
    return 0;  
  }

  if(bytes_received >= MAX_REQUEST_SIZE){
    perror("buffer overflow");
    close(c);
    return -1;
  }  

 return bytes_received;
}

/* parse a http request returns -1 on error, 0 on success*/
int parse_http_request(struct sHttpRequest *request, char *buffer) {
  char *token;
  //extract body if exists
  char *body = strstr(buffer, "\r\n\r\n"); //find immediately body because strtok will destroy string
  if(body != NULL) request->body = body + 4;
  
  //extract method
  token = strtok(buffer, " "); //extract the first token METHOD
  if(token != NULL) {
     strncpy(request->method, token, sizeof(request->method) - 1); //minus 1 , because we need a space for insert \0 at end
     request->method[sizeof(request->method) - 1] = '\0';
  } else {
    fprintf(stderr, "%s\n", "http method not found");
    return -1;
  }

  //extract url
  token = strtok(NULL, " "); /*if we pass NULL a strtok, we say to it to continue on same string */
  if(token != NULL) {
    strncpy(request->url, token, sizeof(request->url) - 1); //minus 1 , because we need a space for insert \0 at end
    request->url[sizeof(request->url) - 1 ] = '\0';
  } else {
    fprintf(stderr, "%s\n", "url not found");
    return -1;
  }

  request->header_count = 0;
  token = strtok(NULL, "\r\n");
  if(token != NULL) {
    strncpy(request->version, token, sizeof(request->version) - 1);
    request->version[sizeof(request->version) - 1] = '0';
  }  

  //extract headers 
  while((token = strtok(NULL, "\r\n")) != NULL && request->header_count < MAX_HEADERS) {
    /* no more tokens to read */
    if(strlen(token) == 0) {
      break;
    }
    char *colon = strchr(token, ':');
    if(colon != NULL) {    

       /* key */
       int key_len = colon - token;
       strncpy(request->headers[request->header_count].key, token, key_len);
       request->headers[request->header_count].key[key_len] = '\0'; 
       
       /*value*/
       char *value_start = colon + 1;
       /*read reamining string*/
       while(value_start && isspace(*value_start)){
         value_start++;
       }
       strncpy(request->headers[request->header_count].value, value_start, sizeof(request->headers[0].value) - 1);
       request->headers[request->header_count].key[sizeof(request->headers[0].key) - 1] = '\0';
       request->headers[request->header_count].value[sizeof(request->headers[0].value) - 1] = '\0';
       request->header_count = request->header_count + 1;
    }
    token = strtok(NULL, "\r\n");
  }

  return 0;
}

void print_http_request(struct sHttpRequest *request) {
  printf("----- HTTP REQUEST ----- \n");
  printf("%s " , request->method);
  printf("%s " , request->url);
  printf("%s\n", request->version);
  for(int i = 0; i < request->header_count ; i++){
    printf("  %s : %s\n" ,request->headers[i].key, request->headers[i].value);
  }
  
  if(request->body != NULL) {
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
  
  // send response
  send(c,response_buffer, strlen(response_buffer), 0);
}

/* verify bytes received and start read_http_request  */
void cli_conn(int c){
  char buffer[MAX_REQUEST_SIZE];
  struct sHttpRequest request;
  
  /* === REQUEST === */
  int bytes_received = read_http_request(c, buffer, sizeof(buffer));

  if(bytes_received == -1){  
    _exit(1);
  }else if(bytes_received == 0){
    _exit(0);
  }

  buffer[bytes_received] = '\0';
  int parse_result = parse_http_request(&request, buffer);
  if(parse_result == -1){
    _exit(1);
  } 
  print_http_request(&request);
  
  /* === RESPONSE  === */ 
  if(strcmp(request.method, "GET") == 0 && strcmp(request.url, "/") == 0) {
    FILE *fp = fopen("index.html", "rb");
    
    if(fp == NULL) {
      fprintf(stderr, "not found index.html");
      send_404(c);
      return;    
    }
    
    /* we go end of file for read position (position = dimensions)*/
    fseek(fp, 0, SEEK_END); 
    long file_size = ftell(fp); 
    fseek(fp, 0, SEEK_SET);
    
   /*creating and set content in buffer*/
    char *file_content = malloc(file_size);
    if(file_content == NULL){
       //TODO ERROR 505 
       fprintf(stderr, "Not enough memory");
       fclose(fp);
       close(c);
       _exit(1);
       return;
    }
   
   fread(file_content, 1, file_size, fp);
   fclose(fp);
   char response_header[512];
   sprintf(response_header,
      "HTTP/1.1 200 OK\r\n"
      "Content-Type: text/html\r\n"
      "Content-Length: %ld\r\n"
      "\r\n",
      file_size);
   send(c, response_header, strlen(response_header), 0);
   send(c, file_content, file_size,0);
   free(file_content);
  
  } else {
    send_404(c);
  }
}

/*returns 0 on error or retuyrn the new client's network*/
int cli_accept(int s) { 
  int c;
  socklen_t addrlen;
  struct sockaddr_in cli; 
  addrlen = 0;
  memset(&cli, 0, sizeof(cli));
   
  /* takes three param. the socket descriptor, the client, the size of address*/
  c = accept(s, (struct sockaddr*) &cli, &addrlen);
  if (c < 0) {
    return 0;
  } 
  return c;
}

int main(int argc, char *argv[]) {
  int s,c; /* file descriptors */
  char *port;
  /* start a program without argument*/
  if (argc < 2) {
    fprintf(stderr, "Usage %s <listening port>\n", argv[0]);
    return -1;
  } else {
    port = argv[1];
  }

  s = srv_init(atoi(port)); /*CONVERT TO INT*/
  if(s == -1) {
    fprintf(stderr, "%s\n" , "accept() error");
    return -1;
  }
  printf("(httpd) Listening on %s:%s\n", LISTENADDR, port);
  while (1) {
    c = cli_accept(s);
    if(!c) {
      fprintf(stderr, "%s\n", "Error accepin");
      continue;
    }
    printf("Incoming connection \n");


    /* 
     * creates a separate process for each client that connect/
     * for the main procceses process: return the new process id
     * for the new process: return 0*
     * */
    
    /* the if handle t he child process and the else handle the parent process  */
    /* that means if the first block is ture execute cli_conn and the child 
     * handles the communication with the client (read , write etc.. )  */
    
    if(!fork()){
      cli_conn(c); /*server id, client id*/
    } else {
      close(c);
      continue; // go for the next listen
    }
  }
  
  return 0;
}

