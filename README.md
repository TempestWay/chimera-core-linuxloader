# LinuxLoader 0.5.4 para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

No Nightly 414da0c9 de 12/12/2026, escolha **Games → LinuxLoader → After Burner Climax**. Selecione apenas o ZIP original com `abc`, `rom/` e `shader/` na raiz. O ZIP de referência tem SHA-1 `AFB3A151D830BFEF3EF7A7E313F305B76D060409`. O nome da distribuição indica Rev. A. O executável interno corresponde ao SHA-1 `2DFFE9C8F6AD783547168820BC219B182906ECB6`.

O core abre a mídia somente para leitura, descompacta os recursos em RAM sob demanda e confere o CRC de cada recurso. EEPROM e SRAM começam em um estado fixo a cada boot e só mudam em memória. Os projetos guardam a identificação do ZIP e os comandos. Mantenha o mesmo ZIP e a mesma versão do core para reproduzir uma gravação. Estados de versões anteriores são incompatíveis.

## Projetos

- **ABC-Manual-ZIP-054-*.chimeraProject** começa com 116 quadros neutros. Ative a gravação com Q. Pressione e solte 5 na fileira superior para inserir a ficha e depois 1 para Start.
- **ABC-Carrier-ZIP-054-*.chimeraProject** contém ficha, Start e gatilho gravados. Reproduza em modo somente leitura.

| Tecla | Função |
| --- | --- |
| 5 / 1 | Ficha / Start |
| Setas | Manche |
| A / S | Acelerar / desacelerar |
| Z / X / C | Canhão / míssil / Climax |
| F2 / F3 | Service / Test. Evite durante o boot normal |

## Desenvolvimento

1. Baixe o artefato do GitHub Actions e coloque `linuxloader-054.chimeraCore` em `build`. O workflow fixa as revisões do miniBox, LinuxLoader e miniz e compila sem arquivos de jogo.
2. Defina `ABC_ZIP` com o caminho completo do ZIP. Execute `python abc_project.py` com Python 3.11 ou superior. O script cria os projetos e registra o caminho local em `build/abc-paths.json`.
3. No Nightly portátil, copie o core para `cores` e o JSON para `Data/projects/<id>/local-paths.json` para cada projeto novo.
4. Com Pillow instalado, execute `python verify_originals.py` para comparar o diagnóstico e a imagem dos primeiros 116 quadros nos dois projetos. Use `python route_check.py` para testar 800 quadros. Os testes usam prioridade baixa e limitam a árvore do processo a 2% da CPU no Windows.

## Limitações

O leitor aceita ZIP32 com entradas armazenadas ou DEFLATE, até 16.384 entradas, 128 MiB por recurso e 2 MiB de diretório central. A emulação i386 e OpenGL é parcial. A introdução ainda pode ficar em branco e há falhas nas bordas da imagem. O core mistura o áudio PCM do jogo em estéreo a 48 kHz. A qualidade do som e a sincronização após LoadState ainda precisam de validação.

Na versão 0.5.4, o teste de 1.200 quadros com o F-15E chegou ao Stage 01 sem erro do core. Para repetir, use o filme Carrier com 400 quadros neutros adicionais e segure Direita nos quadros 189 a 200, contando a partir de zero. A versão anterior esgotava a memória durante a transição de rota porque ignorava a liberação dos blocos.

## Referências

- [LinuxLoader 2.0.0](https://github.com/lindbergh-loader/linuxloader/tree/96334eb3c5bc028d8941ea4e180166f53d06cda7) em ../upstream-linuxloader. O build lê config/config.h, config/gameData.c e patching/patch.c. O cálculo do CRC parcial segue mainW.cpp.
- [LinuxLoader Libretro](https://github.com/WizzardSK/linuxloader-libretro/tree/a52f539985edebb21e0b3f58cd1bfbdf3e9f8149) em ../upstream-libretro. Referência de arquitetura. O core roda dentro do miniBox sem abrir linuxloader.exe.
- [miniz](https://github.com/richgel999/miniz/tree/293d4db1b7d0ffee9756d035b9ac6f7431ef8492) para descompressão DEFLATE.
