chat-server:
	gcc http-server.c main.c -o chat-server

clean:
	rm -f *.o chat-server