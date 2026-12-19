-- Teste de memória: app de desenvolvimento que estoura o limite de propósito, para
-- conferir a tela azul (seção 6). Enter começa a encher a memória; Opt + Q fecha.
local lixo = {}
local enchendo = false

function on_draw()
  ui.limpar()
  ui.texto(120, 10, "Teste de memória", { tamanho = 18, alinha = "centro" })
  local usado, limite = sys.memoria()
  ui.texto(120, 45, string.format("%d KB de %d KB", usado // 1024, limite // 1024), { alinha = "centro" })
  ui.texto(120, 80, "Enter: encher a memória", { tamanho = 12, alinha = "centro", cor = ui.cores.secundario })
end

function on_key(t)
  if t.tecla == "enter" then enchendo = true end
end

function on_tick()
  if not enchendo then return end
  for _ = 1, 20 do lixo[#lixo + 1] = string.rep("x", 1000) .. #lixo end
  local usado, limite = sys.memoria()
  ui.retangulo(0, 40, ui.LARGURA, 22, ui.cores.fundo, true)
  ui.texto(120, 45, string.format("%d KB de %d KB", usado // 1024, limite // 1024), { alinha = "centro" })
end
