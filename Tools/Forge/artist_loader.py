"""Load the local BF16 artist without initializing a disposable FP32 network.

The installed loader constructs a full CPU model, initializes every parameter
and copies over all of those values. For the tested dense checkpoint the
published parameters already have the inference dtype. Bind them directly
and materialize only the rotary table, which is absent from the checkpoint.
Keep the text encoder, VAE, reference handling and sampler on their normal
paths. Other installations and quantized variants use the original loader.
"""
from hashlib import sha256
import importlib
from pathlib import Path


# These private entry points are version-specific. Revalidate on code changes.
ENGINE = {
    "pipeline_ideogram4_6": "7c0bc6fef46185c2e7d9fe3ea92c4ad5d7d44faec8e60c87a7b0b9e4bc37c43b",
    "modeling_ideogram4_6": "ba1157c8d99c27796f136caaa6a2f3a4a2ba353605ac6129c3bde961fa41085a",
}


def supported():
    for name, digest in ENGINE.items():
        module = importlib.import_module("ideogram4." + name)
        if not module.__file__ or sha256(Path(module.__file__).read_bytes()).hexdigest() != digest:
            return False
    return True


def bind(module, tensors, device, dtype):
    import torch

    if not tensors or any(value.dtype != dtype for value in tensors.values()):
        raise ValueError("Expected dense artist weights")
    # A strict match prevents any empty/uninitialized layer from being used.
    module.load_state_dict(tensors, strict=True, assign=True)
    params = list(module.parameters())
    if not params or any(p.is_meta or p.dtype != dtype for p in params):
        raise ValueError("Unbound artist parameters")
    buffers = dict(module.named_buffers())
    if set(buffers) != {"rotary_emb.inv_freq"}:
        raise ValueError("Unexpected artist buffer")
    freq = buffers["rotary_emb.inv_freq"]
    if freq.is_meta or freq.dtype != torch.float32 or not torch.isfinite(freq).all():
        raise ValueError("Invalid position frequencies")
    # A dtype conversion here would round the float32 position frequencies.
    return module.to(device=device).eval()


def transformer(api, config, device, dtype):
    from accelerate import init_empty_weights

    weights = api._load_indexed_or_single_state_dict(config.weights_repo, config.conditional_index_filename)
    weights = api._fuse_diffusers_attention_keys(weights)
    with init_empty_weights(include_buffers=False):
        model = api.Ideogram4_6Transformer(api.Ideogram4_6Config())
    return bind(model, weights, device, dtype)


def assemble(api, config, device, dtype, model):
    tokenizer, encoder = api._load_qwen3_vl(
        config.weights_repo, device, dtype, tokenizer_subfolder=config.tokenizer_subfolder,
        text_encoder_subfolder=config.text_encoder_subfolder)
    vae = api._load_autoencoder(api._resolve_weights_file(config.weights_repo, config.autoencoder_filename),
                                device, dtype)
    return api.Ideogram4_6Pipeline(conditional_transformer=model, text_encoder=encoder,
                                  text_tokenizer=tokenizer, autoencoder=vae, config=config,
                                  device=device, dtype=dtype)


def load(config, *, required=False):
    import torch
    from ideogram4 import Ideogram4_6Pipeline

    device, dtype = torch.device("cuda"), torch.bfloat16
    try:
        if supported():
            from ideogram4 import pipeline_ideogram4_6 as api
            model = transformer(api, config, device, dtype)
        else:
            raise ValueError("Unrecognized artist implementation")
    except (ImportError, OSError, ValueError, AttributeError, KeyError, TypeError, RuntimeError) as error:
        if required or isinstance(error, torch.cuda.OutOfMemoryError):
            raise
        print("Using standard artist loader", type(error).__name__, flush=True)
    else:
        print("Bound dense artist checkpoint", flush=True)
        return assemble(api, config, device, dtype, model)
    return Ideogram4_6Pipeline.from_pretrained(config=config, device=device, dtype=dtype)
