**linuxloader para o Chimera**

Core experimental do [linuxloader](https://github.com/lindbergh-loader/linuxloader) **v3.0.15** para o [Chimera](https://github.com/ToolAssisted-run/chimera)\
Não ofereço suporte nem me responsabilizo pelo uso do código.

`<YOUTUBE>`

## Games:

- After Burner Climax (1.0 Rev. A) (2006-06-19) (Japan, USA, Export) [Sega Lindbergh Yellow] [TP]
- Ghost Squad Evolution (1.0 Rev A) (2007-02-14) [Sega Lindbergh Red] [TP]
- Let's Go Jungle Special (1.0) (2007-01-17) [Sega Lindbergh Yellow] [TP]
- Let's Go JUNGLE! Lost on the Island of Spice (1.0 Rev A) (2007-05-16) (Japan, USA, Export) [Sega Lindbergh Yellow] [TP]
- Rambo (1.0) (2008-07-25) (USA) [Sega Lindbergh Red EX] [TP]
- The House of the Dead 4 (2.0 Rev A) (2005-10-21) (Japan, USA, Export) [Sega Lindbergh Yellow] [TP]
- The House of the Dead 4 Special (1.0) (2006-03-25) (Japan, USA, Export) [Sega Lindbergh Yellow] [TP]
- The House of the Dead EX (Loving Deads) (1.0) (2008-10-27) (Japan) [Sega Lindbergh Red] [TP]

## Let's Go Jungle e The House of the Dead 4 Special

Selecione a versão correspondente em **Games → LinuxLoader → System** e use o ZIP original. Escolha **Boot → Normal** para jogar ou **Boot → Test** para configurar o gabinete. Use 5 para ficha e 1 para Start. A mira usa o mouse e o disparo usa o botão esquerdo.

Os dois Jungle passaram da inicialização dos assentos ou do carregamento do mapa, conforme a versão. No HOTD4 Special, o teste chegou à introdução do Stage 1. O core mantém as duas imagens do Jungle Special em memória e exibe a segunda quando a primeira está vazia.

A campanha, a calibração da mira e a sincronização do Movie após LoadState ainda precisam de validação. Guarde o pacote do core usado para gravar cada Movie.

## The House of the Dead EX

Selecione **Games → LinuxLoader → The House of the Dead EX (Loving Deads) (1.0)** e abra o ZIP original. Use 5 para ficha, 1 para Start, o mouse para mirar e o botão esquerdo para atirar. F2 e F3 correspondem a Service e Test.

O teste de 1.450 quadros chegou à escolha de rota do Stage 1. A campanha completa e a sincronização de Movies após LoadState ainda precisam de validação.

## Ghost Squad Evolution

O teste de 1.750 quadros passou pela seleção de equipamento, pelo tutorial e pelo início da Missão 2, com disparos e aviso de recarga. O restante da campanha ainda precisa de validação.

Selecione **Games → LinuxLoader → Ghost Squad Evolution (1.0 Rev A)**. Abra o ZIP original com a pasta `vsg_l` na raiz. O core usa 640 × 480 e lê os arquivos em memória.

Use o mouse para mirar. O botão esquerdo dispara, o direito recarrega e o do meio ou G aciona o botão de ação. Use C para Change, 5 para ficha, 1 para Start, F2 para Service e F3 para Test.

## Rambo

Selecione **Games → LinuxLoader → Rambo (1.0)** e abra o ZIP original. O core lê `elf/ramboM.elf` e os arquivos do jogo em memória. A resolução é 1360 × 768.

Para o jogador 1, use o mouse para mirar, o botão esquerdo para disparar, o direito para recarregar e o do meio ou G para Rage. Use 5 para inserir ficha e 1 para iniciar.

Para ajustar a dificuldade, crie um projeto com **Boot → Test**. Use F2 para navegar e F3 para confirmar em **Game Assignments**. Saia do menu e use **Game → Export Save Data**. Abra um projeto em modo normal com o ZIP original e o save exportado do Rambo. Guarde esse save junto com o Movie.

## The House of the Dead 4

No Chimera, selecione **Games → LinuxLoader 0.8.0 → The House of the Dead 4** e abra o ZIP original sem extrair. O core usa 1280 × 768.

Para o jogador 1, mova o mouse para mirar. O botão esquerdo dispara, o direito recarrega e o do meio ou a tecla G lança uma granada. Use 5 para inserir uma ficha e 1 para iniciar ou pular cenas.

Para ajustar a dificuldade, crie um projeto em Test Mode. Use F2 (Service) para navegar e F3 (Test) para confirmar. Saia do menu e use **Game → Export Save Data**. Ao criar o projeto do TAS em modo normal, carregue o save exportado do HOTD4 junto com o ZIP original. Guarde esse save para reproduzir o Movie com as mesmas configurações.
