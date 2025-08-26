#!/usr/bin/env python3
"""
Simple HTTP Server for Order Book Engine Web Dashboard
Serves the web interface on localhost:8080
"""

import http.server
import socketserver
import os
import sys
from pathlib import Path

class OrderBookHTTPServer(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        # Change to web directory
        web_dir = Path(__file__).parent / "web"
        os.chdir(web_dir)
        super().__init__(*args, **kwargs)
    
    def end_headers(self):
        # Add CORS headers for development
        self.send_header('Access-Control-Allow-Origin', '*')
        self.send_header('Access-Control-Allow-Methods', 'GET, POST, OPTIONS')
        self.send_header('Access-Control-Allow-Headers', 'Content-Type')
        super().end_headers()
    
    def do_OPTIONS(self):
        # Handle preflight requests
        self.send_response(200)
        self.end_headers()

def main():
    PORT = 8080
    
    # Check if web directory exists
    web_dir = Path(__file__).parent / "web"
    if not web_dir.exists():
        print(f"Error: Web directory not found at {web_dir}")
        print("Please ensure the 'web' directory exists with index.html and script.js")
        sys.exit(1)
    
    # Change to web directory
    os.chdir(web_dir)
    
    try:
        with socketserver.TCPServer(("", PORT), OrderBookHTTPServer) as httpd:
            print(f"🚀 Order Book Engine Web Dashboard")
            print(f"🌐 Server running at http://localhost:{PORT}")
            print(f"📁 Serving files from: {web_dir.absolute()}")
            print(f"🔄 Press Ctrl+C to stop the server")
            print(f"🔗 Open your browser and navigate to: http://localhost:{PORT}")
            print("-" * 60)
            
            httpd.serve_forever()
            
    except KeyboardInterrupt:
        print("\n🛑 Server stopped by user")
    except OSError as e:
        if e.errno == 48:  # Address already in use
            print(f"❌ Error: Port {PORT} is already in use")
            print(f"💡 Try using a different port or stop the process using port {PORT}")
        else:
            print(f"❌ Server error: {e}")
    except Exception as e:
        print(f"❌ Unexpected error: {e}")

if __name__ == "__main__":
    main()
