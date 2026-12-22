PASTA_INSTANCIAS   <- "../Test instances/instancias"
NUM_FOLDS          <- 5
NUCLEOS            <- 25
ORCAMENTO_POR_FOLD <- 1500
SEMENTE_IRACE      <- 2026
FATOR_TEMPO        <- 2.4
PASTA_ALGORITMOS   <- "../Algorithms"
REPETICOES_TESTE   <- 10
SEMENTE_BASE_TESTE <- 1000
RODAR_TESTE        <- TRUE
COMPILADOR         <- "g++"

PARAMETROS <- data.frame(
  nome   = c("beta", "alpha", "gamma", "alpha_curta", "fracao_leva_normal", "tamanho_leva_maximo"),
  tipo   = c("r", "r", "r", "r", "r", "i"),
  minimo = c(0.8, 0.1, 0.5, 0.1, 0.04, 8),
  maximo = c(2.0, 0.8, 0.95, 0.6, 0.20, 30),
  stringsAsFactors = FALSE
)

suppressPackageStartupMessages(library(irace))

obter_pasta_script <- function() {
  args <- commandArgs(trailingOnly = FALSE)
  arquivo <- sub("^--file=", "", args[grep("^--file=", args)])
  if (length(arquivo) == 1) return(dirname(normalizePath(arquivo)))
  for (i in rev(seq_along(sys.frames()))) {
    of <- sys.frames()[[i]]$ofile
    if (!is.null(of)) return(dirname(normalizePath(of)))
  }
  if (requireNamespace("rstudioapi", quietly = TRUE) && rstudioapi::isAvailable()) {
    caminho <- rstudioapi::getSourceEditorContext()$path
    if (nzchar(caminho)) return(dirname(normalizePath(caminho)))
  }
  getwd()
}

caminho <- function(...) normalizePath(file.path(...), winslash = "/", mustWork = FALSE)
eh_windows <- .Platform$OS.type == "windows"
sufixo_exe <- if (eh_windows) ".exe" else ""
aspas <- function(x) shQuote(x, type = if (eh_windows) "cmd" else "sh")

BASE <- obter_pasta_script()
setwd(BASE)
cat("Pasta de trabalho:", BASE, "\n")

compilar <- function(fonte, executavel, flags) {
  if (file.exists(executavel) && file.exists(fonte) && file.mtime(fonte) <= file.mtime(executavel)) return(invisible())
  if (!file.exists(fonte)) stop("Fonte nao encontrado: ", fonte)
  cmd <- paste(COMPILADOR, flags, "-o", aspas(executavel), aspas(fonte))
  cat("Compilando:", cmd, "\n")
  saida <- suppressWarnings(system(cmd, intern = TRUE))
  status <- attr(saida, "status")
  if (length(saida) > 0) cat(saida, sep = "\n")
  if ((!is.null(status) && status != 0) || !file.exists(executavel)) stop("Falha ao compilar ", fonte)
}

ALGORITMOS <- caminho(BASE, PASTA_ALGORITMOS)
exe_hgrr   <- caminho(BASE, paste0("hgrr", sufixo_exe))
exe_runner <- caminho(BASE, paste0("target_runner", sufixo_exe))
exe_orq    <- caminho(BASE, paste0("orquestrador", sufixo_exe))
compilar(caminho(ALGORITMOS, "hgrr.cpp"), exe_hgrr, paste("-O3 -std=c++17", paste0("-I", aspas(ALGORITMOS))))
compilar(caminho(BASE, "target_runner.cpp"), exe_runner, "-O2 -std=c++17")
if (RODAR_TESTE) compilar(caminho(ALGORITMOS, "orquestrador.cpp"), exe_orq, "-O2 -std=c++17 -pthread")

fixos_completos <- paste0("--fator_tempo=", FATOR_TEMPO)
writeLines(fixos_completos, caminho(BASE, "parametros_fixos.txt"))

arquivos <- list.files(caminho(BASE, PASTA_INSTANCIAS), pattern = "\\.json$", full.names = TRUE)
if (length(arquivos) == 0) stop("Nenhuma instancia .json em ", caminho(BASE, PASTA_INSTANCIAS))
numeros <- as.integer(sub("\\D*(\\d+).*", "\\1", basename(arquivos)))
instancias <- data.frame(arquivo = normalizePath(arquivos, winslash = "/"), nome = basename(arquivos),
                         numero = numeros, stringsAsFactors = FALSE)
instancias <- instancias[order(instancias$numero), ]
instancias$fold <- ((instancias$numero - 1) %% NUM_FOLDS) + 1
write.csv(instancias[, c("nome", "fold")], caminho(BASE, "folds.csv"), row.names = FALSE)
cat("Instancias:", nrow(instancias), "| por fold:", paste(table(instancias$fold), collapse = " "), "\n")

pasta_kfold <- caminho(BASE, "kfold")
dir.create(pasta_kfold, showWarnings = FALSE)
linhas_parametros <- sprintf('%s "--%s=" %s (%s, %s)', PARAMETROS$nome, PARAMETROS$nome, PARAMETROS$tipo,
                             format(PARAMETROS$minimo), format(PARAMETROS$maximo))
arquivo_parametros <- caminho(pasta_kfold, "parameters.txt")
writeLines(linhas_parametros, arquivo_parametros)

executar_irace <- function(argumentos) {
  ns <- asNamespace("irace")
  if (exists("irace_cmdline", envir = ns)) get("irace_cmdline", envir = ns)(argumentos)
  else get("irace.cmdline", envir = ns)(argumentos)
}

melhor_configuracao <- function(arquivo_log) {
  resultados <- read_logfile(arquivo_log)
  ids <- resultados$iterationElites
  id_melhor <- ids[length(ids)]
  conf <- resultados$allConfigurations
  conf[conf$.ID. == id_melhor, PARAMETROS$nome, drop = FALSE]
}

argumentos_configuracao <- function(conf) {
  paste(sprintf("--%s=%s", names(conf), sapply(conf, function(v) format(v, digits = 6))), collapse = " ")
}

configuracoes <- list()
for (k in seq_len(NUM_FOLDS)) {
  pasta_fold <- caminho(pasta_kfold, paste0("fold_", k))
  dir.create(pasta_fold, showWarnings = FALSE)
  arquivo_conf <- caminho(pasta_fold, "melhor_configuracao.csv")
  if (file.exists(arquivo_conf)) {
    cat("\nFold", k, ": calibracao ja concluida, reaproveitando.\n")
  } else {
    cat("\n========== Fold", k, ": irace treinando nos outros folds ==========\n")
    treino <- instancias$arquivo[instancias$fold != k]
    arquivo_treino <- caminho(pasta_fold, "instancias_treino.txt")
    writeLines(treino, arquivo_treino)
    pasta_exec <- caminho(pasta_fold, "irace")
    dir.create(pasta_exec, showWarnings = FALSE)
    arquivo_log <- caminho(pasta_fold, "irace.Rdata")
    arquivo_recuperacao <- caminho(pasta_fold, "irace_recuperacao.Rdata")
    recuperar <- file.exists(arquivo_log) && file.size(arquivo_log) > 0
    if (recuperar) {
      file.copy(arquivo_log, arquivo_recuperacao, overwrite = TRUE)
      cat("Retomando o irace do fold", k, "a partir do ultimo ponto salvo.\n")
    }
    cenario <- c(
      sprintf('targetRunner = "%s"', exe_runner),
      sprintf('parameterFile = "%s"', arquivo_parametros),
      sprintf('trainInstancesFile = "%s"', arquivo_treino),
      'trainInstancesDir = ""',
      sprintf('execDir = "%s"', pasta_exec),
      sprintf('logFile = "%s"', arquivo_log),
      sprintf("maxExperiments = %d", as.integer(ORCAMENTO_POR_FOLD)),
      sprintf("parallel = %d", as.integer(NUCLEOS)),
      sprintf("seed = %d", as.integer(SEMENTE_IRACE + k)),
      "deterministic = 0",
      if (recuperar) sprintf('recoveryFile = "%s"', arquivo_recuperacao)
    )
    nomes_validos <- names(defaultScenario())
    nomes_cenario <- trimws(sub("=.*$", "", cenario))
    ignorados <- cenario[!nomes_cenario %in% nomes_validos]
    if (length(ignorados) > 0) cat("Aviso: opcoes nao suportadas por esta versao do irace foram ignoradas:", paste(nomes_cenario[!nomes_cenario %in% nomes_validos], collapse = ", "), "\n")
    cenario <- cenario[nomes_cenario %in% nomes_validos]
    arquivo_cenario <- caminho(pasta_fold, "scenario.txt")
    writeLines(cenario, arquivo_cenario)
    executar_irace(c("--scenario", arquivo_cenario))
    conf <- melhor_configuracao(arquivo_log)
    write.csv(conf, arquivo_conf, row.names = FALSE)
  }
  conf <- read.csv(arquivo_conf)
  configuracoes[[k]] <- cbind(fold = k, conf)
  cat("Melhor configuracao do fold", k, ":", argumentos_configuracao(conf), "\n")

  if (RODAR_TESTE) {
    pasta_teste <- caminho(pasta_fold, "instancias_teste")
    dir.create(pasta_teste, showWarnings = FALSE)
    teste <- instancias$arquivo[instancias$fold == k]
    faltando <- teste[!file.exists(caminho(pasta_teste, basename(teste)))]
    if (length(faltando) > 0) file.copy(faltando, pasta_teste)
    extra <- paste(fixos_completos, argumentos_configuracao(conf))
    argumentos <- c(
      paste0("--instancias=", pasta_teste),
      paste0("--saida=", caminho(pasta_fold, "resultados_teste.csv")),
      "--metodos=hgrr",
      paste0("--fontes=", ALGORITMOS),
      paste0("--binarios=", BASE),
      paste0("--nucleos=", NUCLEOS),
      paste0("--repeticoes=", REPETICOES_TESTE),
      paste0("--semente_base=", SEMENTE_BASE_TESTE),
      paste0("--extra=", extra)
    )
    tipo_aspas <- if (eh_windows) "cmd" else "sh"
    cat("\n---------- Fold", k, ": testando nas", length(teste), "instancias que ficaram de fora ----------\n")
    status <- system2(exe_orq, shQuote(argumentos, type = tipo_aspas))
    if (status != 0) stop("Orquestrador terminou com erro no fold ", k)
  }
}

tabela_conf <- do.call(rbind, configuracoes)
write.csv(tabela_conf, caminho(BASE, "configuracoes_kfold.csv"), row.names = FALSE)
cat("\nConfiguracoes por fold salvas em configuracoes_kfold.csv\n")
print(tabela_conf)
final_conf <- as.data.frame(lapply(tabela_conf[, PARAMETROS$nome], median))
write.csv(final_conf, caminho(BASE, "configuracao_final.csv"), row.names = FALSE)
cat("Configuracao final (mediana dos folds):", argumentos_configuracao(final_conf), "\n")

if (RODAR_TESTE) {
  partes <- lapply(seq_len(NUM_FOLDS), function(k) {
    arq <- caminho(pasta_kfold, paste0("fold_", k), "resultados_teste.csv")
    if (!file.exists(arq)) return(NULL)
    d <- read.csv(arq, stringsAsFactors = FALSE)
    names(d)[names(d) == "hgrr"] <- "hgrr_kfold"
    d$fold <- k
    d
  })
  final <- do.call(rbind, partes)
  final$numero <- as.integer(sub("\\D*(\\d+).*", "\\1", final$instancia))
  final <- final[order(final$numero), c("instancia", "fold", "hgrr_kfold")]
  write.csv(final, caminho(BASE, "resultados_hgrr_kfold.csv"), row.names = FALSE)
  cat("Resultados finais (", nrow(final), "instancias) em resultados_hgrr_kfold.csv\n")
}
