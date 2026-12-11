// cf_llm — runs a local language model (llama.cpp, GGUF) for the Story
// Studio's AI writer (TD-027). A separate program, so a model that cannot be
// read or runs out of memory never takes the editor down with it.
//
//   cf_llm --info --model <file.gguf>
//       Prints one JSON object about the model (name, parameters, context,
//       chat template) and exits.
//
//   cf_llm --model <file.gguf> [--threads N] [--ctx N] [--max-tokens N]
//          [--temp T] [--seed S]
//       Reads a JSON request from stdin: {"system": "...", "user": "..."}.
//       Writes the answer to stdout as it is made (UTF-8, unbuffered).
//       Progress lines go to stderr ("loaded", "prompt <n>", "done <n> <tok/s>").
//       Exit codes: 0 done, 1 bad arguments or request, 2 model not loaded,
//       3 prompt too long, 4 generation failed.

#include "llama.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include <chrono>
#include <clocale>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

struct Options {
    QString model;
    bool info = false;
    int threads = 0;
    int ctx = 4096;
    int maxTokens = 1500;
    double temp = 0.7;
    quint32 seed = 1234;
};

void fail(const char* text)
{
    std::fprintf(stderr, "error: %s\n", text);
    std::fflush(stderr);
}

std::string metaString(const llama_model* model, const char* key)
{
    std::vector<char> buf(512);
    const int n = llama_model_meta_val_str(model, key, buf.data(), buf.size());
    return n > 0 ? std::string(buf.data(), std::min<size_t>(size_t(n), buf.size() - 1)) : std::string();
}

int printInfo(const Options& o)
{
    llama_model_params mp = llama_model_default_params();
    mp.vocab_only = true; // fast: no weights
    mp.progress_callback = [](float, void*) { return true; };
    mp.n_gpu_layers = 0;
    llama_model* model = llama_model_load_from_file(o.model.toUtf8().constData(), mp);
    if (!model) {
        fail("The model cannot be read.");
        return 2;
    }
    const char* tmpl = llama_model_chat_template(model, nullptr);
    QJsonObject info{
        {QStringLiteral("name"), QString::fromStdString(metaString(model, "general.name"))},
        {QStringLiteral("architecture"), QString::fromStdString(metaString(model, "general.architecture"))},
        {QStringLiteral("licence"), QString::fromStdString(metaString(model, "general.license"))},
        {QStringLiteral("parameters"), double(llama_model_n_params(model))},
        {QStringLiteral("chatTemplate"), tmpl != nullptr && *tmpl != 0},
    };
    llama_model_free(model);
    const QByteArray out = QJsonDocument(info).toJson(QJsonDocument::Compact);
    std::fwrite(out.constData(), 1, size_t(out.size()), stdout);
    std::fputc('\n', stdout);
    return 0;
}

/// The chat prompt. ChatML models that think first (Qwen 3) are told not
/// to, with an empty thinking block, so the answer starts at once.
std::string chatPrompt(const llama_model* model, const std::string& system, const std::string& user)
{
    const char* tmpl = llama_model_chat_template(model, nullptr);
    const std::string t = tmpl ? tmpl : "";
    if (t.empty() || t.find("<|im_start|>") != std::string::npos) {
        std::string p = "<|im_start|>system\n" + system + "<|im_end|>\n<|im_start|>user\n" + user +
                        "<|im_end|>\n<|im_start|>assistant\n";
        if (t.find("<think>") != std::string::npos)
            p += "<think>\n\n</think>\n\n";
        return p;
    }
    const llama_chat_message messages[] = {{"system", system.c_str()}, {"user", user.c_str()}};
    std::vector<char> buf(system.size() * 2 + user.size() * 2 + 1024);
    int n = llama_chat_apply_template(tmpl, messages, 2, true, buf.data(), int(buf.size()));
    if (n > int(buf.size())) {
        buf.resize(size_t(n));
        n = llama_chat_apply_template(tmpl, messages, 2, true, buf.data(), int(buf.size()));
    }
    if (n < 0) // unknown template: plain text
        return system + "\n\n" + user + "\n\n";
    return std::string(buf.data(), size_t(n));
}

int generate(const Options& o)
{
    QFile in;
    if (!in.open(stdin, QIODevice::ReadOnly)) {
        fail("No request.");
        return 1;
    }
    const QByteArray raw = in.readAll();
    QJsonParseError error{};
    const QJsonObject request = QJsonDocument::fromJson(raw, &error).object();
    if (error.error != QJsonParseError::NoError || !request.contains(QStringLiteral("user"))) {
        fail("The request is not valid JSON with a \"user\" text.");
        return 1;
    }
    const std::string system = request.value(QStringLiteral("system")).toString().toStdString();
    const std::string user = request.value(QStringLiteral("user")).toString().toStdString();

    llama_model_params mp = llama_model_default_params();
    mp.n_gpu_layers = 0; // CPU: works on every laptop
    static int shown = -1;
    mp.progress_callback = [](float progress, void*) {
        const int percent = int(progress * 100);
        if (percent / 10 != shown / 10) { // every 10 %
            shown = percent;
            std::fprintf(stderr, "loading %d\n", percent);
            std::fflush(stderr);
        }
        return true;
    };
    llama_model* model = llama_model_load_from_file(o.model.toUtf8().constData(), mp);
    if (!model) {
        fail("The model cannot be loaded (damaged file, unknown kind of model, or not enough memory).");
        return 2;
    }
    const llama_vocab* vocab = llama_model_get_vocab(model);

    const int threads = o.threads > 0 ? o.threads
                                      : std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 8);
    llama_context_params cp = llama_context_default_params();
    cp.n_ctx = uint32_t(o.ctx);
    cp.n_batch = uint32_t(std::min(o.ctx, 512));
    cp.n_threads = threads;
    cp.n_threads_batch = threads;
    llama_context* ctx = llama_init_from_model(model, cp);
    if (!ctx) {
        fail("Not enough memory for the model's working space.");
        llama_model_free(model);
        return 2;
    }
    std::fprintf(stderr, "loaded\n");
    std::fflush(stderr);

    const std::string prompt = chatPrompt(model, system, user);
    const int needed = -llama_tokenize(vocab, prompt.c_str(), int(prompt.size()), nullptr, 0, true, true);
    std::vector<llama_token> tokens(size_t(std::max(needed, 0)));
    if (needed <= 0 ||
        llama_tokenize(vocab, prompt.c_str(), int(prompt.size()), tokens.data(), int(tokens.size()), true, true) < 0) {
        fail("The request cannot be read by the model.");
        return 1;
    }
    if (int(tokens.size()) + 64 > o.ctx) {
        fail("The story is too long for the model.");
        return 3;
    }
    std::fprintf(stderr, "prompt %d\n", int(tokens.size()));
    std::fflush(stderr);

    llama_sampler* sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(sampler, llama_sampler_init_penalties(llama_vocab_n_tokens(vocab), 256, 1.08f, 0, 0));
    llama_sampler_chain_add(sampler, llama_sampler_init_top_k(40));
    llama_sampler_chain_add(sampler, llama_sampler_init_top_p(0.9f, 1));
    if (o.temp <= 0) {
        llama_sampler_chain_add(sampler, llama_sampler_init_greedy());
    } else {
        llama_sampler_chain_add(sampler, llama_sampler_init_temp(float(o.temp)));
        llama_sampler_chain_add(sampler, llama_sampler_init_dist(o.seed));
    }

    llama_batch_ext* batch = llama_batch_ext_init(ctx);
    const auto start = std::chrono::steady_clock::now();
    int status = 0;
    int made = 0;
    llama_pos pos = 0;
    const llama_token* next = tokens.data();
    int count = int(tokens.size());
    llama_token token = 0;
    while (made < o.maxTokens) {
        // Feed the prompt in pieces of n_batch, then one token at a time.
        for (int done = 0; done < count;) {
            const int n = std::min<int>(count - done, int(cp.n_batch));
            llama_batch_ext_clear(batch);
            for (int i = 0; i < n; ++i) {
                const int32_t idx = llama_batch_ext_add_token(batch, 0, next[done + i]);
                const llama_pos p = pos + i;
                llama_batch_ext_set_pos(batch, idx, &p);
            }
            llama_batch_ext_set_output_logits(batch, n - 1, done + n == count);
            if (llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) {
                status = 4;
                break;
            }
            pos += n;
            done += n;
        }
        if (status != 0)
            break;
        if (pos + 1 >= o.ctx)
            break; // context full: stop with what there is
        token = llama_sampler_sample(sampler, ctx, -1);
        if (llama_vocab_is_eog(vocab, token))
            break;
        char piece[256];
        const int n = llama_token_to_piece(vocab, token, piece, sizeof piece, 0, false);
        if (n > 0) {
            std::fwrite(piece, 1, size_t(n), stdout);
            std::fflush(stdout);
        }
        ++made;
        next = &token;
        count = 1;
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (status == 4)
        fail("The model stopped with an error.");
    std::fprintf(stderr, "done %d %.1f\n", made, seconds > 0 ? made / seconds : 0.0);
    std::fflush(stderr);

    llama_batch_ext_free(batch);
    llama_sampler_free(sampler);
    llama_free(ctx);
    llama_model_free(model);
    return status;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv); // arguments as UTF-8, also on Windows
    std::setlocale(LC_NUMERIC, "C");
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    Options o;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args.at(i);
        const bool hasValue = i + 1 < args.size();
        bool ok = true;
        if (a == QLatin1String("--info"))
            o.info = true;
        else if (a == QLatin1String("--model") && hasValue)
            o.model = args.at(++i);
        else if (a == QLatin1String("--threads") && hasValue)
            o.threads = std::clamp(args.at(++i).toInt(&ok), 0, 64);
        else if (a == QLatin1String("--ctx") && hasValue)
            o.ctx = std::clamp(args.at(++i).toInt(&ok), 512, 32768);
        else if (a == QLatin1String("--max-tokens") && hasValue)
            o.maxTokens = std::clamp(args.at(++i).toInt(&ok), 1, 16384);
        else if (a == QLatin1String("--temp") && hasValue)
            o.temp = std::clamp(args.at(++i).toDouble(&ok), 0.0, 2.0);
        else if (a == QLatin1String("--seed") && hasValue)
            o.seed = args.at(++i).toUInt(&ok);
        else
            ok = false;
        if (!ok) {
            fail(QStringLiteral("Unknown or incomplete argument: %1").arg(a).toUtf8().constData());
            return 1;
        }
    }
    if (o.model.isEmpty() || !QFileInfo(o.model).isFile()) {
        fail("No model file (--model).");
        return 1;
    }

    llama_log_set(
        [](ggml_log_level level, const char* text, void*) {
            if (level >= GGML_LOG_LEVEL_ERROR)
                std::fputs(text, stderr);
        },
        nullptr);
    llama_backend_init();
    const int result = o.info ? printInfo(o) : generate(o);
    llama_backend_free();
    return result;
}
