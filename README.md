# LiFus

Gravador de pendrives para Linux. Cria pendrives de instalação do Windows e do Linux, no estilo do
[Rufus](https://rufus.ie), que só existe para Windows.

O LiFus é um projeto independente. **Não é uma versão oficial do Rufus** e também não tem relação com o
[Lufus](https://github.com/Hog185/Lufus), outro programa com nome e objetivo parecidos.

| Windows | Linux, tema escuro |
|---|---|
| ![Janela do LiFus com uma ISO do Windows 11 e as opções de instalação](docs/windows.png) | ![Janela do LiFus com o Linux Mint e 12 GB de persistência](docs/linux.png) |

## O que ele faz

- **Instalação do Windows 8 ou mais novo**, em PCs com UEFI (inclusive com Secure Boot) ou BIOS.
- **Windows 10 e 11 do seu jeito:** dispensa TPM, Secure Boot e RAM mínima, dispensa a conta Microsoft, desativa a coleta de
  dados, cria uma conta local, usa o idioma e o fuso do seu PC, desativa o BitLocker e remove Copilot, Teams e OneDrive.
- **Instalação silenciosa do Windows 11:** apaga o disco do PC e instala sem perguntar nada. Só funciona em PCs com um único disco.
- **PCs antigos:** pendrive do Windows só para BIOS, com uma partição de Windows apenas, e correções para BIOS que não encontra o pendrive.
- **Vários pendrives ao mesmo tempo**, com uma só senha. Se um falhar, os outros continuam.
- **Windows To Go:** o Windows roda direto do pendrive, em PCs com UEFI.
- **ISOs Linux** copiando os arquivos (o resto do pendrive fica livre) ou por cópia exata (DD). O programa sugere o modo.
- **Persistência** para Ubuntu, Mint, Debian Live e derivados: arquivos e configurações ficam guardados entre reinícios.
- **Imagens compactadas:** `.gz`, `.xz`, `.zst`, `.bz2` e `.zip`.
- **Download do Windows 10 e 11** direto da Microsoft.
- **Formatação** em FAT32, NTFS, exFAT e ext4, e pendrive com **FreeDOS**.
- **Cópia do pendrive** para um arquivo `.img` ou `.img.zst`.
- **Conferência:** relê o pendrive depois de gravar, calcula MD5, SHA-1, SHA-256 e SHA-512 da imagem, procura blocos ruins e
  descobre pendrives com capacidade falsa. Se quiser, o próprio pendrive confere os arquivos a cada início em UEFI.
- **Falhas passageiras:** quando o pendrive falha por um instante, o LiFus tenta de novo até cinco vezes em vez de desistir.

## Instalação

Baixe o arquivo da versão mais recente em [Releases](https://github.com/diegofurukawa/lifus/releases/latest).
Os pacotes são para computadores de 64 bits (x86_64).

### Pop!_OS, Ubuntu e Debian: arquivo `.deb`

Funciona no Pop!_OS e Ubuntu 22.04 ou mais novo e no Debian 12 ou mais novo. Abra o arquivo com dois cliques e clique em
Instalar, ou use o terminal na pasta do download:

```
sudo apt install ./lifus_*_amd64.deb
```

Para remover: `sudo apt remove lifus`.

### Outras distribuições: AppImage

Não precisa instalar. Nas propriedades do arquivo, permita a execução como programa e abra com dois cliques, ou:

```
chmod +x LiFus-*-x86_64.AppImage
./LiFus-*-x86_64.AppImage
```

O sistema precisa ter o `pkexec`, que pede a senha de administrador e já vem nas distribuições comuns, e o FUSE.
Para remover, apague o arquivo.

### Atualizar

Não há atualização automática. Baixe a versão nova e instale por cima, ou troque o AppImage.

## Como usar

1. Arraste a ISO para a janela ou clique em **Escolher arquivo**. Para baixar o Windows, clique em **Baixar Windows**.
2. Conecte o pendrive. Se houver só um, ele já vem escolhido.
3. Ajuste as opções, se quiser, e clique em **Gravar pendrive**. Confira o nome do pendrive na confirmação e digite sua senha.

**Tudo o que está no pendrive é apagado.** Salvar o pendrive em um arquivo, checksums, log, idioma e tema ficam no menu ☰.

### Proteção dos seus discos

- Só pendrives e cartões aparecem na lista. Para usar um HD ou SSD USB, clique em **Mostrar HDs USB**, que volta desligado a
  cada abertura. A confirmação então exige digitar o nome do disco.
- O disco do sistema, discos em uso com swap, LVM, RAID ou criptografia e o disco onde está a ISO nunca aparecem.
- A parte do programa que tem permissão de administrador refaz essas verificações e não grava se o pendrive foi trocado.

### Bom saber

- **Senha da conta local:** a conta é criada sem senha. O Windows pede para definir uma em um dos primeiros acessos. Para
  continuar sem senha, deixe os campos vazios.
- **Sem internet na instalação:** na tela de rede, clique em **Eu não tenho internet**.
- **Windows To Go** precisa de cerca de 23 GB para o Windows 11, ou seja, um pendrive de 32 GB ou mais. Use um rápido: em
  pendrives comuns o Windows fica lento. Os discos internos do PC ficam desligados, para proteger seus dados. Dá para ligá-los no
  Gerenciamento de Disco.
- **PC antigo que não inicia pelo pendrive:** em **Avançado**, escolha o esquema de partição MBR e **Só BIOS (PC antigo)**. Se ainda não
  funcionar, ligue **Correções para BIOS antigo**, em **Propriedades avançadas do drive**.
- **Instalação silenciosa:** só pode ser ligada com conta local, idioma deste PC, sem coleta de dados e com GPT. O nome do pendrive
  recebe "(SILENT)". Se o PC tiver mais de um disco, contando HDs USB e cartões, a instalação para e nada é apagado. Tire o pendrive
  quando o PC reiniciar, ou deixe o disco interno em primeiro lugar na ordem de início.
- **Vários pendrives:** o menor deles define os limites. HDs USB são gravados um por vez.
- **Pular o espaço sem uso:** na cópia exata de imagens `.img` com ext4, o LiFus não grava o espaço livre. Dados antigos do pendrive
  podem continuar nesse espaço. Imagens compactadas são gravadas por inteiro.
- **FreeDOS** só inicia em PCs com BIOS ou com CSM ativado.
- **O download do Windows** depende da página da Microsoft, que às vezes recusa pedidos. Nesse caso, o LiFus abre a página oficial
  no navegador.
- **Espaço temporário:** ao copiar os arquivos de uma ISO, o LiFus primeiro os reúne em `/var/tmp`, porque o pendrive grava muito
  mais rápido em sequência. O espaço usado é o tamanho da ISO, ou cerca de 15 GB no Windows To Go, mais 2 GB de folga, e é
  liberado no fim. Com vários pendrives, multiplique pelo número deles. Sem esse espaço, ele grava direto no pendrive, mais devagar e
  sem as novas tentativas.
- **Pop!_OS:** o programa escolhe a cópia exata, que inicia em BIOS e UEFI. Para escolher MBR ou GPT ou ligar as correções para BIOS
  antigo, mude para **Copiar arquivos (ISO)** e abra **Avançado**. Ele não inicia em NTFS, por isso só há FAT32.
- **Proxmox** só inicia por cópia exata, e o programa já escolhe esse modo.
- **Nome de pendrives Linux:** ao copiar os arquivos, os espaços do nome viram `_`, porque alguns sistemas procuram o pendrive pelo nome.

## O que foi testado

Em máquinas virtuais, com pendrives virtuais:

| Imagem | Resultado |
|---|---|
| Windows 11 25H2 em português, UEFI com Secure Boot, sem TPM | Instalado até a área de trabalho, com conta local, fuso do Brasil e sem Copilot e Teams |
| Windows 11 25H2 em português, BIOS, sem TPM | Instalado até a configuração inicial |
| Windows 11 26H2 em português, instalação silenciosa, UEFI, um disco | Instalado até a área de trabalho sem nenhuma pergunta |
| O mesmo pendrive, em um PC com dois discos | Para com um aviso e não apaga nada |
| Windows 10 22H2 em português, só BIOS, com as correções para BIOS antigo | O instalador abre em BIOS |
| Windows To Go com Windows 11 25H2, Secure Boot | Chega à área de trabalho, reinicia e mantém o disco interno desligado |
| Ubuntu 26.04, com persistência | Inicia em BIOS e com Secure Boot |
| Linux Mint 22.3, com persistência | Inicia em BIOS e UEFI, e um arquivo criado continua lá após reiniciar |
| Pop!_OS 24.04, cópia exata | Inicia em UEFI |
| Pop!_OS 26.04, cópia exata | Abre o instalador em BIOS e UEFI |
| Pop!_OS 22.04, 24.04 e 26.04, cópia de arquivos com MBR | Inicia em BIOS e UEFI |
| Pop!_OS 26.04, cópia de arquivos com GPT | Inicia em UEFI |
| Pop!_OS 26.04, cópia de arquivos com as correções para BIOS antigo | Inicia em BIOS |
| Debian 13.7 (netinst) | O menu do instalador abre em BIOS e com Secure Boot, também com a conferência a cada início |
| GParted Live 1.8.1 | Inicia em BIOS e com Secure Boot |
| Clonezilla Live 3.3.5 | Inicia em BIOS |
| WinPE 11 Sergei Strelec 2026.11.25 | Chega à área de trabalho em BIOS e com Secure Boot |
| Ventoy LiveCD 1.1.19 | Inicia em BIOS e UEFI |
| FreeDOS, com teclado brasileiro | Inicia em BIOS |

O `.deb` foi instalado no Ubuntu 22.04 e 24.04 e no Debian 12 e 13. O AppImage foi aberto no Ubuntu 22.04 e no Fedora 45.

**Ainda não faz:** Windows 7 e anteriores, Windows To Go em BIOS, computadores ARM, imagens VHD e FFU, e outros idiomas além de
português e inglês.

## Problemas?

Abra o log pelo botão ao lado do tema, salve e anexe em [Issues](https://github.com/diegofurukawa/lifus/issues). O log contém o nome
dos seus discos e o caminho da imagem.

## Desenvolvimento

Só é preciso ter o Docker. Para compilar, testar e gerar os pacotes em `build/packages`:

```
packaging/build.sh
```

Os testes que gravam rodam em uma máquina virtual, com pendrives virtuais, e nunca tocam nos discos do PC. Eles precisam de `/dev/kvm`:

```
docker build -t lifus-test tests/vm
tests/vm/create-guest.sh build/guest
tests/vm/run.sh build/guest build/vm /pasta/das/isos tests/vm/test-raw.sh a.img:2G
```

A primeira linha de cada `tests/vm/test-*.sh` diz quais pendrives ele usa. `tools/preview/shots.sh` recria as capturas da interface.

### Publicar uma versão

1. Atualize a versão no `CMakeLists.txt`, a data em `packaging/io.github.diegofurukawa.lifus.metainfo.xml` e o `CHANGELOG.md`.
2. Envie a mudança e crie a tag com o mesmo número: `git tag v1.2.0 && git push origin v1.2.0`.
3. O GitHub Actions compila, testa e publica o `.deb`, o AppImage e o `SHA256SUMS` em Releases.

## Créditos e licença

O LiFus segue os métodos do [Rufus](https://github.com/pbatard/rufus), de Pete Batard, e usa código e arquivos dele, como o
[UEFI:NTFS](https://github.com/pbatard/uefi-ntfs). O download do Windows segue o [Fido](https://github.com/pbatard/Fido), do mesmo autor.
Também usa ou se baseia em [BCD-SYS](https://github.com/jpz4085/BCD-SYS), [GRUB](https://www.gnu.org/software/grub/),
[FreeDOS](https://www.freedos.org), [wimlib](https://wimlib.net), [hivex](https://libguestfs.org/hivex.3.html),
[NTFS-3G](https://github.com/tuxera/ntfs-3g), [libarchive](https://www.libarchive.org), [Qt](https://www.qt.io) e na fonte
[Inter](https://rsms.me/inter/). Os detalhes estão em [packaging/copyright](packaging/copyright).

Licença: [GPL 3](LICENSE) ou posterior. O programa não tem nenhuma garantia. Windows é uma marca da Microsoft, e você precisa de uma
licença válida para usá-lo.
