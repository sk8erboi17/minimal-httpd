
# **blogc**

A lightweight, multi-process HTTP server implementation in C. It serves static HTML files, handles basic routing, and performs simple dynamic content injection.

## **Features**

* **Multi-process Concurrency:** Uses fork() to handle multiple client connections simultaneously.
* **Routing Logic:**
  * **Root (/):** Serves index.html.
  * **Blog Posts (/posts/filename.html):** Serves specific HTML files located in the posts/ directory.
  * **404 Handling:** Returns a  404 response for missing files or directory traversal attempts (..).
* **Dynamic Injection:** Automatically scans the posts/ directory and injects a list of links into index.html by replacing the {{BLOG\_POSTS\_PLACEHOLDER}} tag.

## **Prerequisites**

To run correctly, the server requires the following directory structure in the same location as the executable:

```
├── httpd               \# The compiled executable
├── index.html          \# Main entry file (must contain {{BLOG\_POSTS\_PLACEHOLDER}})
└── posts/              \# Directory containing .html files for blog posts
    ├── post1.html
    └── post2.html
```
## **Build & Run**

### **1\. Compile**

You can compile the server using:
make all
### **2\. Start the Server**

Run the executable providing the desired port number as an argument:

./httpd 8080

The server will bind to 127.0.0.1 on port 8080\.
