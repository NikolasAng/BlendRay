#!/usr/bin/env python3
"""LoRA / QLoRA fine-tuning script for BlendRay's custom Qwen2.5-1.5B SDF generator.

For fast free GPU training (~10-20 minutes), upload train_blendray_sdf_colab.ipynb + dataset/*.jsonl
to Google Colab (T4 GPU). Use this script directly if running on a CUDA workstation (or with --allow-cpu).
"""

import argparse
import os
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="Fine-tune Qwen2.5-1.5B-Instruct on BlendRay SDF JSONL pairs")
    parser.add_argument("--train", default=os.path.join("dataset", "train.jsonl"), help="Training chat JSONL path")
    parser.add_argument("--val", default=os.path.join("dataset", "val.jsonl"), help="Validation chat JSONL path")
    parser.add_argument("--base-model", default="Qwen/Qwen2.5-1.5B-Instruct", help="Base HuggingFace model ID or path")
    parser.add_argument("--out-dir", default=os.path.join("models", "lora_out"), help="Output directory for LoRA / merged HF weights")
    parser.add_argument("--epochs", type=float, default=3.0)
    parser.add_argument("--lr", type=float, default=2e-4)
    parser.add_argument("--lora-r", type=int, default=16)
    parser.add_argument("--max-len", type=int, default=2048)
    parser.add_argument("--batch-size", type=int, default=2)
    parser.add_argument("--grad-accum", type=int, default=8)
    parser.add_argument("--max-steps", type=int, default=-1)
    parser.add_argument("--merge", action="store_true", help="Merge LoRA adapter into fp16 HuggingFace weights after training")
    parser.add_argument("--allow-cpu", action="store_true", help="Allow CPU training (very slow; recommended only for smoke tests)")
    args = parser.parse_args()

    missing = []
    for mod in ("torch", "transformers", "peft", "datasets"):
        try:
            __import__(mod)
        except ImportError:
            missing.append(mod)
    if missing:
        print("Missing Python packages for LoRA training:", ", ".join(missing))
        print("Install with:")
        print("  pip install torch transformers peft datasets accelerate bitsandbytes")
        return 1

    import torch
    from datasets import load_dataset
    from peft import LoraConfig, get_peft_model, prepare_model_for_kbit_training
    from transformers import (
        AutoModelForCausalLM,
        AutoTokenizer,
        DataCollatorForSeq2Seq,
        Trainer,
        TrainingArguments,
    )

    has_cuda = torch.cuda.is_available()
    if not has_cuda and not args.allow_cpu:
        print("INFO: No CUDA GPU detected on this machine (torch CUDA available = False).")
        print("Training a 1.5B model on CPU takes many hours. Recommended free GPU workflow:")
        print("  1. Upload plugins/ai_worker/train_blendray_sdf_colab.ipynb + dataset/train.jsonl + dataset/val.jsonl to Google Colab (T4 GPU).")
        print("  2. Download the produced blendray-sdf-1.5b-q4_k_m.gguf into plugins/ai_worker/models/.")
        print("To force CPU training locally anyway (or run a --max-steps 2 smoke test), pass --allow-cpu.")
        return 0

    if not os.path.isfile(args.train):
        print(f"ERROR: Training dataset not found: {args.train}", file=sys.stderr)
        return 1

    data_files = {"train": args.train}
    has_val = bool(args.val and os.path.isfile(args.val))
    if has_val:
        data_files["validation"] = args.val

    ds = load_dataset("json", data_files=data_files)
    tokenizer = AutoTokenizer.from_pretrained(args.base_model, trust_remote_code=True)
    if tokenizer.pad_token is None:
        tokenizer.pad_token = tokenizer.eos_token

    def tokenize_fn(example):
        text = tokenizer.apply_chat_template(
            example["messages"],
            tokenize=False,
            add_generation_prompt=False,
        )
        tok = tokenizer(text, truncation=True, max_length=args.max_len)
        tok["labels"] = tok["input_ids"].copy()
        return tok

    tokenized = ds.map(tokenize_fn, remove_columns=ds["train"].column_names, desc="Tokenizing SDF dataset")

    load_kwargs = {"trust_remote_code": True}
    use_4bit = False
    if has_cuda:
        try:
            from transformers import BitsAndBytesConfig
            import bitsandbytes  # noqa: F401

            load_kwargs["quantization_config"] = BitsAndBytesConfig(
                load_in_4bit=True,
                bnb_4bit_quant_type="nf4",
                bnb_4bit_compute_dtype=torch.float16,
                bnb_4bit_use_double_quant=True,
            )
            load_kwargs["device_map"] = "auto"
            use_4bit = True
        except Exception:
            load_kwargs["torch_dtype"] = torch.float16
            load_kwargs["device_map"] = "auto"
    else:
        load_kwargs["torch_dtype"] = torch.float32

    model = AutoModelForCausalLM.from_pretrained(args.base_model, **load_kwargs)
    if use_4bit:
        model = prepare_model_for_kbit_training(model)

    lora_cfg = LoraConfig(
        r=args.lora_r,
        lora_alpha=args.lora_r * 2,
        lora_dropout=0.05,
        bias="none",
        task_type="CAUSAL_LM",
        target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"],
    )
    model = get_peft_model(model, lora_cfg)
    model.print_trainable_parameters()

    os.makedirs(args.out_dir, exist_ok=True)
    train_args = TrainingArguments(
        output_dir=args.out_dir,
        num_train_epochs=args.epochs,
        max_steps=args.max_steps,
        per_device_train_batch_size=args.batch_size,
        per_device_eval_batch_size=args.batch_size,
        gradient_accumulation_steps=args.grad_accum,
        learning_rate=args.lr,
        lr_scheduler_type="cosine",
        warmup_ratio=0.04,
        logging_steps=10,
        save_strategy="epoch",
        eval_strategy="epoch" if has_val else "no",
        fp16=has_cuda,
        report_to="none",
        use_cpu=not has_cuda,
    )

    trainer = Trainer(
        model=model,
        args=train_args,
        train_dataset=tokenized["train"],
        eval_dataset=tokenized["validation"] if has_val else None,
        data_collator=DataCollatorForSeq2Seq(tokenizer, pad_to_multiple_of=8, return_tensors="pt"),
    )
    trainer.train()

    adapter_dir = os.path.join(args.out_dir, "adapter")
    model.save_pretrained(adapter_dir)
    tokenizer.save_pretrained(adapter_dir)
    print(f"Saved LoRA adapter -> {adapter_dir}")

    if args.merge:
        from peft import PeftModel

        merged_dir = os.path.join(args.out_dir, "merged_hf")
        base = AutoModelForCausalLM.from_pretrained(
            args.base_model,
            torch_dtype=torch.float16 if has_cuda else torch.float32,
            device_map="auto" if has_cuda else None,
            trust_remote_code=True,
        )
        merged = PeftModel.from_pretrained(base, adapter_dir).merge_and_unload()
        merged.save_pretrained(merged_dir, safe_serialization=True)
        tokenizer.save_pretrained(merged_dir)
        print(f"Saved merged HF model -> {merged_dir}")
        print("\nNext: Convert to Q4_K_M GGUF using llama.cpp:")
        print(f"  python llama.cpp/convert_hf_to_gguf.py {merged_dir} --outfile blendray-sdf-1.5b-f16.gguf --outtype f16")
        print("  ./llama.cpp/build/bin/llama-quantize blendray-sdf-1.5b-f16.gguf blendray-sdf-1.5b-q4_k_m.gguf q4_k_m")
        print("Then copy blendray-sdf-1.5b-q4_k_m.gguf into plugins/ai_worker/models/ and BlendRay auto-uses it!")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
