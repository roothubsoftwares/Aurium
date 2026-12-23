-- Exemplo da janela padrão do sistema (ui.pasta): pastas, arquivos e uma página de conteúdo.
-- O sistema cuida dos blocos, da lista, das setas, da rolagem e do tamanho do texto; o app só
-- diz o que há dentro.

local montanhas = {
  { pasta = L.america, { "Aconcágua", 6961, "Argentina" }, { "Pico da Neblina", 2995, L.brasil },
    { "Pico da Bandeira", 2891, L.brasil } },
  { pasta = L.asia, { "Everest", 8849, "Nepal, China" }, { "K2", 8611, L.k2 } },
  { pasta = L.europa, { "Mont Blanc", 4806, L.montblanc }, { "Matterhorn", 4478, L.matterhorn } },
  { pasta = L.vazia },
}

local grupo, montanha          -- o que está aberto (nil = a tela de fora)
local mostrarInicio, mostrarGrupo, mostrarMontanha

function mostrarInicio(foco)
  grupo, montanha = nil, nil
  local itens = {}
  for i, g in ipairs(montanhas) do
    itens[i] = { nome = g.pasta, icone = #g > 0 and "pasta" or "pasta_vazia" }
  end
  ui.pasta { titulo = L.titulo, itens = itens, foco = foco, ao_abrir = function(i) mostrarGrupo(i) end }
end

function mostrarGrupo(i, foco)
  grupo, montanha = i, nil
  local g, itens = montanhas[i], {}
  for k, m in ipairs(g) do itens[k] = { nome = m[1], icone = "texto" } end
  ui.pasta {
    titulo = L.titulo .. "/" .. g.pasta,
    itens = itens, modo = "lista", foco = foco,
    ao_abrir = function(k) mostrarMontanha(k) end,
    ao_voltar = function() mostrarInicio(i) end,
  }
end

function mostrarMontanha(k)
  montanha = k
  local m = montanhas[grupo][k]
  ui.pasta {
    titulo = L.titulo .. "/" .. montanhas[grupo].pasta .. "/" .. m[1],
    desenhar = function(x, y, w, h)          -- a área livre da janela
      ui.triangulo(20, y + h - 8, 70, y + 16, 120, y + h - 8, ui.cores.destaque)
      ui.triangulo(60, y + 28, 70, y + 16, 80, y + 28, ui.cor("#B3E5FC"))
      ui.texto(132, y + 18, m[2] .. " m", { tamanho = 18 })
      ui.texto(132, y + 42, m[3], { tamanho = 12, cor = ui.cores.secundario })
    end,
  }
end

function on_start() mostrarInicio() end

function on_resume(e)
  if e.montanha then grupo = e.grupo; mostrarMontanha(e.montanha)
  elseif e.grupo then mostrarGrupo(e.grupo, e.foco)
  else mostrarInicio(e.foco) end
end

function on_suspend()
  return { grupo = grupo, montanha = montanha, foco = ui.pasta_foco() },
         grupo and montanhas[grupo].pasta or L.titulo
end

-- Chega aqui o que a janela não usa: na página de conteúdo, todas as teclas; no começo, o Esc.
function on_key(t)
  if montanha and (t.tecla == "esc" or t.tecla == "del" or t.tecla == "esquerda") then
    mostrarGrupo(grupo, montanha)
  elseif t.tecla == "esc" then
    sys.fechar()
  end
end
