# server.py -- la page d'essai des fichiers donnes a une page (depot, Ctrl+V), de la selection et de WebGL : index.html sur
# 127.0.0.1:18081 (10.0.2.2 dans QEMU) ; ce que la page dit va dans DOSSIER/r.txt. python3 -I server.py DOSSIER [PORT]
import http.server,os,sys
P=sys.argv[1];H0=os.path.dirname(os.path.abspath(__file__))
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        b=open(H0+'/index.html','rb').read() if s.path.split('?')[0]=='/' else b''
        s.send_response(200);s.send_header('Content-Type','text/html; charset=utf-8');s.send_header('Content-Length',str(len(b)));s.end_headers();s.wfile.write(b)
    def do_POST(s):
        d=s.rfile.read(int(s.headers['Content-Length'])).decode();open(P+'/r.txt','a').write(d+'\n')
        s.send_response(200);s.send_header('Content-Length','0');s.end_headers()
    def log_message(s,*a):pass
http.server.ThreadingHTTPServer(('127.0.0.1',int(sys.argv[2]) if len(sys.argv)>2 else 18081),H).serve_forever()
