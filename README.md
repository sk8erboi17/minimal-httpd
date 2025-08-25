# Minimal HTTP Server

This is a simple **HTTP server**. It's a minimal implementation designed to serve a single web page.


### How It Works

The server operates on a fundamental **request-response model**:
1. **Listening**  
   The server binds to a specific network address and port, entering a listening state to await incoming connections from clients (like a web browser).
2. **Accepting Connections**  
   When a client attempts to connect, the server accepts the connection and creates a new socket dedicated to communication with that specific client.
3. **Request Handling**  
   The server reads the HTTP request sent by the client. This request is a text-based message containing a method (e.g., `GET`), a URL (`/`), and headers.
4. **Parsing**  
   The program's core logic analyzes the raw request to extract its components, such as the requested URL and method.
5. **Responding**  
   Based on the parsed request:
   - If the request is a **GET** for the root URL (`/`), the server searches for a file named `index.html`.  
     If the file is found, the server constructs an HTTP response with a **200 OK** status code, includes the content of `index.html`, and sends it back to the client.
   - For any other request, the server sends a **404 Not Found** response, indicating that the requested resource could not be found.
6. **Concurrency**  
   To handle multiple clients simultaneously, the server uses **process forking**. For each new connection, a new  child process is created to handle that client's request.  

# Build & Run

To compile the server:

```bash
make all
```

To start the server (replace <server_port> with the desired port, e.g., 8080):
```bash
./httpd <server_port>
```

