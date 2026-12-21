CC = gcc
CFLAGS = -Wall -Wextra

client:client_v1.o ds18b20.o socket.o packet.o third_party/rxi-log/log.o client_database.o
	$(CC) -o $@ $^ -lsqlite3

client_v1.o: client_v1.c ds18b20.h socket.h packet.h third_party/rxi-log/log.h database.h
	$(CC) $(CFLAGS) -c client_v1.c -o client_v1.o 

ds18b20.o: ds18b20.c ds18b20.h
	$(CC) $(CFLAGS) -c ds18b20.c -o ds18b20.o

socket.o: socket.c socket.h
	$(CC) $(CFLAGS) -c socket.c -o socket.o

packet.o: packet.c packet.h
	$(CC) $(CFLAGS) -c packet.c -o packet.o

third_party/rxi-log/log.o: third_party/rxi-log/log.c third_party/rxi-log/log.h
	$(CC) $(CFLAGS) -c $< -o $@

client_database.o: database.c database.h
	$(CC) $(CFLAGS) -c $< -o $@
        
SQLITE_INC = $(HOME)/sqlite-dev-3.37.2-2/usr/include

server: server_v1.c packet.o Makefile
	$(CC) $(CFLAGS) -I"$(SQLITE_INC)" -o $@ $< packet.o -l:libsqlite3.so.0
