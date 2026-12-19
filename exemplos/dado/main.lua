-- Dado: app de exemplo do Aurium OS (licença MIT).
-- Mostra a API: desenho (ui), teclas (on_key), animação (on_tick), textos por idioma (L),
-- arquivos do app (dados) e a suspensão em JSON (on_suspend / on_resume).

local quantos = 1        -- dados na mesa (1 a 3)
local valores = { 1 }
local jogadas = 0        -- total de jogadas, guardado em dados/jogadas.txt
local rolando = 0        -- passos que faltam da animação

-- Posição dos pontos de cada face (-1, 0, 1 em x e y).
local PONTOS = {
  { { 0, 0 } },
  { { -1, -1 }, { 1, 1 } },
  { { -1, -1 }, { 0, 0 }, { 1, 1 } },
  { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } },
  { { -1, -1 }, { 1, -1 }, { 0, 0 }, { -1, 1 }, { 1, 1 } },
  { { -1, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 1, 1 } },
}

local LADO, ESPACO, CENTRO_Y = 40, 12, 54

local function x_do_dado(i)
  local largura = quantos * LADO + (quantos - 1) * ESPACO
  return 120 - largura // 2 + (i - 1) * (LADO + ESPACO) + LADO // 2
end

local function desenhar_dado(cx, cy, valor)
  ui.retangulo(cx - 20, cy - 20, LADO, LADO, ui.cores.branco, true, 6)
  ui.retangulo(cx - 20, cy - 20, LADO, LADO, ui.cores.secundario, false, 6)
  for _, p in ipairs(PONTOS[valor]) do
    ui.circulo(cx + p[1] * 11, cy + p[2] * 11, 4, ui.cores.preto, true)
  end
end

local function desenhar_mesa()
  ui.retangulo(0, CENTRO_Y - 22, ui.LARGURA, LADO + 4, ui.cores.fundo, true)
  for i = 1, quantos do desenhar_dado(x_do_dado(i), CENTRO_Y, valores[i]) end
end

local function desenhar_placar()
  local soma = 0
  for i = 1, quantos do soma = soma + valores[i] end
  ui.retangulo(0, 84, ui.LARGURA, 18, ui.cores.fundo, true)
  ui.texto(10, 84, L.total .. ": " .. soma)
  ui.texto(230, 84, L.jogadas .. ": " .. jogadas, { alinha = "direita" })
end

local function ajustar_quantos(n)
  quantos = math.max(1, math.min(3, n))
  for i = 1, quantos do valores[i] = valores[i] or 1 end
end

function on_start()
  jogadas = tonumber(dados.ler("jogadas.txt") or "0") or 0
end

function on_resume(estado)
  on_start()
  ajustar_quantos(estado.quantos or 1)
  for i = 1, quantos do valores[i] = (estado.valores or {})[i] or 1 end
end

function on_suspend()
  -- O segundo valor é a linha de resumo que aparece no cartão da Visão de tarefas.
  local soma = 0
  for i = 1, quantos do soma = soma + valores[i] end
  return { quantos = quantos, valores = valores }, quantos .. " × d6, " .. L.total .. " " .. soma
end

function on_draw()
  ui.limpar()
  ui.texto(120, 4, L.titulo, { tamanho = 18, alinha = "centro" })
  desenhar_mesa()
  desenhar_placar()
  ui.texto(120, 104, L.instrucao, { tamanho = 10, alinha = "centro", cor = ui.cores.secundario })
end

function on_key(t)
  if t.tecla == "enter" and rolando == 0 then
    rolando = 6
  elseif t.tecla == "esquerda" or t.tecla == "direita" then
    ajustar_quantos(quantos + (t.tecla == "direita" and 1 or -1))
    on_draw()
  end
end

function on_tick()
  if rolando == 0 then return end
  for i = 1, quantos do valores[i] = math.random(6) end
  desenhar_mesa()
  rolando = rolando - 1
  if rolando == 0 then
    jogadas = jogadas + 1
    dados.gravar("jogadas.txt", tostring(jogadas))
    desenhar_placar()
    sys.bip()
  end
end
