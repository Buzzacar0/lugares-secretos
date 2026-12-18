# 👽 Lugares Secretos

**Teleporte para interiores escondidos do GTA VI e traga objetos raros para perto de você.**

Addon do **[Buzzacaro Menu](https://github.com/Buzzacar0/buzzacaro-menu)** para GTA VI (Xbox 1.0.2.1 no PC). Feito pelo **Buzzacaro** para os vídeos do canal.

[![Baixar](https://img.shields.io/github/v/release/Buzzacar0/lugares-secretos?label=baixar&style=for-the-badge)](../../releases/latest)

> Não inclui nenhum arquivo do jogo. GTA VI é marca da Take-Two Interactive; este projeto não tem ligação com a Rockstar Games.

## O que faz

- **Aliens e OVNI**: interior do OVNI, laboratório subaquático com a sala dos aliens, laboratório secreto subterrâneo, galpão da conspiração alien;
- **interiores escondidos**: escritório no céu (820 m), casa no céu, Malibu Club, showroom subterrâneo, hotel secreto, lanchonete e hangar escondidos, navio Lazaretto, iate Platypus IV e outros;
- **objetos raros na sua frente**: ninho de ovos alien, OVNIs da cutscene e do trailer, nave da abdução, bolas de cristal, 8 planetas, mandíbula de tubarão, ou **qualquer modelo pelo nome**;
- liga os IPLs perto do destino para o interior aparecer inteiro; chega congelado para não cair, com ajuste de altura e **Voltar Para Onde Eu Estava**.

## Teclas e menu

Tudo pelo menu **F4 > Addons > Lugares Secretos**.

## Requisitos

- GTA VI no PC, build **Xbox 1.0.2.1**, rodando no [Vodka](https://github.com/skuza-oss/vodka)
- [ViceHook](https://github.com/0x000NULL/vicehook) (`ViceHook.dll` na pasta `mods`)
- **[Buzzacaro Menu](https://github.com/Buzzacar0/buzzacaro-menu)** (o `Kerosene.asi` na pasta `mods`): o addon aparece dentro dele

## Instalação

1. Baixe o zip em [Releases](../../releases/latest).
2. Copie `LugaresSecretos.asi` para a pasta `mods` do jogo, ao lado do `Kerosene.asi` (Buzzacaro Menu).
   Opcional: veja **Lista de IPLs** abaixo.
3. Abra o jogo (ou aperte **Insert** com ele aberto para recarregar). No jogo: **F4 > Addons**.

## Lista de IPLs (recomendado)

Para ligar os IPLs ao teleportar, o addon lê um `ipls.txt` na pasta de dados dele. A lista é da [Alchyy/RAGE-Strings-Resources-Discoveries](https://github.com/Alchyy/RAGE-Strings-Resources-Discoveries) e não vem aqui: rode o **`baixar_ipls.bat`** do zip, que baixa os arquivos de lá e monta o `ipls.txt`. Depois copie ele para:

```
mods\Kerosene\addons\meumod.lugaressecretos\ipls.txt
```

Sem ele, os teleportes funcionam, mas alguns interiores podem aparecer vazios.

## Compilar

Precisa do Visual Studio 2022 (ou Build Tools) com **Desenvolvimento para desktop com C++**. Dê dois cliques em `build.bat`: sai `LugaresSecretos.asi` na mesma pasta. O SDK do ViceHook já vem em `vicehook/`.

## Créditos

- Coordenadas e IPLs: [Alchyy/RAGE-Strings-Resources-Discoveries](https://github.com/Alchyy/RAGE-Strings-Resources-Discoveries) (`GTA6/Coordinates`).
- [ViceHook](https://github.com/0x000NULL/vicehook), de Ethan Aldrich (MIT): o SDK em `vicehook/` mantém a licença e o aviso dele; os nomes dos natives vêm do NativeDB do [ScriptHook VI](https://github.com/modpapi/scripthook-vi) (CC BY 4.0, `vicehook/LICENSE-nativedb`).
- [Kerosene](https://github.com/ACDevkit/Kerosene), de ACDevkit e colaboradores (MIT): a API de addons (`kerosene_addon.h`, `LICENSE-Kerosene.txt`), base do Buzzacaro Menu.

## Licença

MIT. Veja `LICENSE`.
