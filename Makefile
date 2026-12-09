CC = gcc
CFLAGS = -Wall -Wextra

.DEFAULT_GOAL := client
-include Makefile.server

client:client_v1.o ds18b20.o socket.o packet.o
	$(CC) -o client client_v1.o ds18b20.o socket.o packet.o

client_v1.o: client_v1.c ds18b20.h socket.h packet.h
	$(CC) $(CFLAGS) -c client_v1.c -o client_v1.o 

ds18b20.o: ds18b20.c ds18b20.h
	$(CC) $(CFLAGS) -c ds18b20.c -o ds18b20.o

socket.o: socket.c socket.h
	$(CC) $(CFLAGS) -c socket.c -o socket.o

packet.o: packet.c packet.h
		$(CC) $(CFLAGS) -c packet.c -o packet.o
