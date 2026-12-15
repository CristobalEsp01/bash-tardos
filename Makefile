CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -pthread -Iinclude
# libstdc++ estatica: el ejecutable funciona en otros Linux aunque tengan otra version de g++
LDFLAGS  = -static-libstdc++ -static-libgcc

SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = bin

TARGET_MAIN  = $(BIN_DIR)/SistOpe
TARGET_ADMIN = $(BIN_DIR)/admin
TARGET_MULTI = $(BIN_DIR)/multi
TARGET_SERVIDOR = $(BIN_DIR)/servidor
TARGET_CLIENTE = $(BIN_DIR)/cliente
TARGET_BUSCADOR = $(BIN_DIR)/buscador
TARGET_CACHE    = $(BIN_DIR)/cache
TARGET_MOTOR    = $(BIN_DIR)/motor
TARGET_INDICE      = $(BIN_DIR)/indice
TARGET_RENDIMIENTO = $(BIN_DIR)/rendimiento

COMMON  = config.cpp userModule.cpp profileModule.cpp
SRC_MAIN  = main.cpp palindromoModule.cpp conteoTextoModule.cpp conteoArchModule.cpp $(COMMON) indiceInvModule.cpp
SRC_ADMIN = admin.cpp $(COMMON)
SRC_MULTI = matmul.cpp

OBJ_MAIN  = $(addprefix $(OBJ_DIR)/,$(SRC_MAIN:.cpp=.o))
OBJ_ADMIN = $(addprefix $(OBJ_DIR)/,$(SRC_ADMIN:.cpp=.o))
OBJ_MULTI = $(addprefix $(OBJ_DIR)/,$(SRC_MULTI:.cpp=.o))
OBJ_SERVIDOR = $(OBJ_DIR)/servidor.o $(OBJ_DIR)/juego.o $(OBJ_DIR)/config.o
OBJ_CLIENTE = $(OBJ_DIR)/cliente.o $(OBJ_DIR)/config.o
# Buscador con cache: tres programas independientes que comparten busqueda.cpp
OBJ_BUSCADOR = $(OBJ_DIR)/buscador.o $(OBJ_DIR)/busqueda.o $(OBJ_DIR)/config.o
OBJ_CACHE    = $(OBJ_DIR)/cache.o $(OBJ_DIR)/busqueda.o $(OBJ_DIR)/config.o
OBJ_MOTOR    = $(OBJ_DIR)/motor.o $(OBJ_DIR)/busqueda.o $(OBJ_DIR)/config.o
OBJ_INDICE      = $(OBJ_DIR)/indice.o $(OBJ_DIR)/indiceInvModule.o $(OBJ_DIR)/config.o
OBJ_RENDIMIENTO = $(OBJ_DIR)/rendimiento.o $(OBJ_DIR)/config.o

.PHONY: all clean run

all: $(TARGET_MAIN) $(TARGET_ADMIN) $(TARGET_MULTI) $(TARGET_SERVIDOR) $(TARGET_CLIENTE) \
     $(TARGET_BUSCADOR) $(TARGET_CACHE) $(TARGET_MOTOR) $(TARGET_INDICE) $(TARGET_RENDIMIENTO)

$(TARGET_MAIN): $(OBJ_MAIN) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_ADMIN): $(OBJ_ADMIN) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_MULTI): $(OBJ_MULTI) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_SERVIDOR): $(OBJ_SERVIDOR) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_CLIENTE): $(OBJ_CLIENTE) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_BUSCADOR): $(OBJ_BUSCADOR) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_CACHE): $(OBJ_CACHE) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_MOTOR): $(OBJ_MOTOR) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_INDICE): $(OBJ_INDICE) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET_RENDIMIENTO): $(OBJ_RENDIMIENTO) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)	

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp $(wildcard include/*.h) $(wildcard src/*.h) | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN_DIR) $(OBJ_DIR):
	mkdir -p $@

# Ejemplo: make run ARGS='-u MaxAR -p 1001 -f data/LIBROS/drama/hamlet_shakespeare.txt'
run: all
	./$(TARGET_MAIN) $(ARGS)

clean:
	rm -rf $(OBJ_DIR) $(TARGET_MAIN) $(TARGET_ADMIN) $(TARGET_MULTI) $(TARGET_SERVIDOR) $(TARGET_CLIENTE) \
	      $(TARGET_BUSCADOR) $(TARGET_CACHE) $(TARGET_MOTOR) $(TARGET_INDICE) $(TARGET_RENDIMIENTO)
