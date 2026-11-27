# DDT — Base de Dados Distribuída

Projecto de Laboratório de Redes de Computadores I.

## Grupo 5
- Laerson Dias — 20230361
- Acácio Santos — 20230071

## Tecnologias
- Linguagem C
- Sockets TCP e UDP
- Vagrant
- Ubuntu

## Ficheiros
- ddt.c — Implementação dos nós.
- boot_server.c — Implementação do Boot Server.
- Vagrantfile — Configuração da máquina virtual.

## Compilação
gcc -Wall -Wextra -o boot_server boot_server.c
gcc -Wall -Wextra -o ddt ddt.c

## Execução
Iniciar primeiro o Boot Server:
./boot_server

Depois iniciar um nó:
./ddt -t 6001 -i 127.0.0.1 -p 58000

## Comandos disponíveis
join, show, search, leave e exit.
