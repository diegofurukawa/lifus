# Mudanças

## Próxima versão

- Tempo restante correto: soma o tempo de cada etapa, com a velocidade de cada uma, e aparece desde o início. Um começo lento do
  pendrive não vira mais "faltam 2 horas". O LiFus lembra a velocidade de cada pendrive para acertar mais na próxima vez.

## 1.2.1

- Muito menos memória: reunir os arquivos de uma ISO de 3,7 GB ocupava até 5,6 GB de cache e agora ocupa cerca de 250 MB.
- Reunir os arquivos no PC tem velocidade estável. Antes o sistema podia frear essa etapa e deixar a barra quase parada.

## 1.2.0

- Pop!_OS também por cópia de arquivos, com escolha de MBR ou GPT e correções para BIOS antigo.
- A cópia exata de um Linux mostra se o pendrive inicia em BIOS, em UEFI ou nos dois.
- Corrigidos pendrives Linux que não iniciavam quando o sistema procura o pendrive pelo nome e o nome tinha espaços.

## 1.1.0

- Vários pendrives ao mesmo tempo, com uma só senha. A falha de um não afeta os outros.
- PCs antigos: pendrive do Windows só para BIOS e correções para BIOS que não encontra o pendrive.
- Instalação silenciosa do Windows 11, que para sem apagar nada se o PC tiver mais de um disco.
- Validação UEFI: o pendrive confere os próprios arquivos a cada início.
- Novas tentativas quando o pendrive falha por um instante. A conferência agora diz onde está a primeira diferença.
- A cópia exata pula o espaço livre de partições ext4 em imagens não compactadas.
- Corrigido o download do Windows em sistemas sem idioma definido.

## 1.0.0

Primeira versão.

- Pendrives de instalação do Windows 8 ou mais novo para UEFI (com Secure Boot) e BIOS.
- Opções para o Windows 10 e 11: sem exigência de TPM, Secure Boot e RAM, sem conta Microsoft, sem coleta de dados, conta local,
  idioma e fuso deste PC, sem BitLocker e sem Copilot, Teams e OneDrive.
- Windows To Go para PCs com UEFI.
- ISOs Linux por cópia de arquivos, com persistência opcional, ou por cópia exata, inclusive de imagens compactadas.
- Download do Windows 10 e 11 direto da Microsoft.
- Formatação em FAT32, NTFS, exFAT e ext4, e pendrive com FreeDOS.
- Gravação em sequência, rápida também em pendrives simples, com velocidade, tempo restante e cancelamento imediato.
- Cópia do pendrive para um arquivo, checksums, busca por blocos ruins e detecção de capacidade falsa.
- Pacotes `.deb` e AppImage, em português e inglês, com temas claro e escuro.
