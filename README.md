# LinuxLoader 0.4.2 para Chimera

O Nightly 414da0c9 de 12/12/2026 lista o core em **Games → LinuxLoader → After Burner Climax**. O único sistema é ABCLIMAX, correspondente ao DVP-0009B Rev B. A versão 0.4.2 abre os arquivos originais em modo de leitura. O jogo, a EEPROM, a SRAM e os recursos ficam na pasta ABCLIMAX. Nenhum arquivo do jogo é incorporado ao pacote do core.

## Abrir no Chimera

Reinicie o Chimera para detectar o pacote em cores. Use Abrir projeto com um dos arquivos na pasta build. A criação manual pelo assistente exigiria associar todos os recursos. A primeira conferência dos arquivos pode demorar.

- **ABC-Manual-Original-042-*.chimeraProject** começa com 116 quadros neutros. Ative a gravação com Q. Pressione e solte 5 na fileira superior para inserir a ficha e depois 1 para Start.
- **ABC-Carrier-Original-042-*.chimeraProject** contém ficha, Start e gatilho gravados. Reproduza em modo somente leitura para acompanhar a seleção do F-14D.

Os projetos e estados de versões antigas continuam associados aos respectivos cores. Crie novos estados para a 0.4.2.

| Tecla | Função |
| --- | --- |
| 5 / 1 | Ficha / Start |
| Setas | Manche |
| A / S | Acelerar / desacelerar |
| Z / X / C | Canhão / míssil / Climax |
| F2 / F3 | Service / Test. Evite durante o boot normal |

## Como os arquivos são montados

O slot game recebe o abc original sem extensão. O slot data recebe eeprom.bin, sram.bin e recursos de rom, rom/as, rom/movie, rom/adx, rom/adx/voice e shader/asm. O Nightly de 12/12 falhou ao montar o 508º arquivo. Para o teste até a rota, cada projeto referencia 480 originais. O projeto usa a lista explícita de abc-resources.txt. Inclui as variantes de shader do convés e do mar, parte das vozes e o F-14D padrão. Inclui a sequência as_h010 da primeira rota. Algumas pinturas alternativas e arquivos de fases posteriores ficaram fora desta seleção. Os pedidos de vozes ausentes retornam falha de abertura normal. Outras cenas podem precisar de mais recursos. O projeto contém nomes e hashes SHA-1. O nome de cada projeto identifica tanto a compilação quanto a seleção de arquivos. Uma alteração nos shaders gera outro projeto e preserva a gravação anterior. A lista privada abc-paths.json guarda caminhos locais para o cache de cada projeto. O arquivo abc-resources.txt contém apenas nomes, sem dados do jogo. Os nomes precisam ser únicos, pois o miniBox monta os arquivos pelo nome base. As alterações da placa permanecem na memória.

## Fluxo de desenvolvimento

Use Python 3.11 ou superior com Pillow, Consolas, LLVM x64 do Visual Studio 2022 Build Tools, miniBox (MINIBOX) e os fontes do linuxloader (LINUXLOADER) nas revisões fixadas em .github/workflows/core.yml. ABC_DIR pode indicar outra pasta original e CHIMERA_RUN outro executável de teste.

1. Execute `python originals.py` para conferir o executável e indexar os originais. Repita se mudar os arquivos ou o caminho.
2. Extraia o artefato linuxloader-042.chimeraCore do GitHub Actions em build. A compilação local no Windows com `python build.py` é opcional.
3. Execute `python abc_project.py` para criar os projetos. O programa preserva os filmes existentes e informa os identificadores.
4. Execute `python verify_originals.py` para testar os dois filmes com GPU. O teste verifica os slots, os diagnósticos e os quadros capturados.
5. Para instalar no Nightly portátil, copie o core para cores e associe build/abc-paths.json como Data/projects/<id>/local-paths.json para cada projeto novo. Não substitua caches de outros projetos.

A 0.4.2 dispensa os arquivos .pack, .nv e .elf gerados.

## Limitações

A introdução ainda tem fundo claro. Áudio mudo, rede simulada, threads cooperativas e implementação parcial de i386 e OpenGL. O voo completo ainda não foi validado. Quando um estado perde os objetos OpenGL, a reconstrução repete os comandos registrados desde o boot e pode demorar.

## Referências

- [LinuxLoader 2.0.0](https://github.com/lindbergh-loader/linuxloader/tree/96334eb3c5bc028d8941ea4e180166f53d06cda7) em ../upstream-linuxloader. O build lê config/config.h, config/gameData.c e patching/patch.c. O cálculo do CRC parcial segue mainW.cpp.
- [LinuxLoader Libretro](https://github.com/WizzardSK/linuxloader-libretro/tree/a52f539985edebb21e0b3f58cd1bfbdf3e9f8149) em ../upstream-libretro. Referência de arquitetura. O core roda dentro do miniBox sem abrir linuxloader.exe.

## GitHub Actions

O workflow core.yml compila em um runner Windows do GitHub e valida o arquivo gerado sem dados da placa. O artefato contém apenas o core. Para testar localmente, extraia o pacote em build e execute python route_check.py após indexar o jogo. Esse teste usa prioridade baixa e limita a árvore do processo a 2% da CPU do Windows. Ele termina sem iniciar o jogo se o limite não puder ser aplicado.
