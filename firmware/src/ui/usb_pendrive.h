#pragma once
// O cartão SD como pendrive (CLAUDE.md, 9.10 e seção 3; 2026-12-23): o aviso, a tela enquanto o
// computador está com o cartão e a volta. Aberto pelo Aurium Remote e pelo Armazenamento.

namespace usb_pendrive {

// Só um administrador. Volta quando o cartão já é do sistema de novo; quem chamou redesenha a tela.
// true = a tela tem de sair (bloqueio ou outra tela pedida).
bool executar();

}  // namespace usb_pendrive
