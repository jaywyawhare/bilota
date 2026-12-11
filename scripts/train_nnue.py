import glob, math, os, sys, threading, queue, time
import numpy as np
import torch

RECORD = np.dtype([("occupied", "<u8"), ("pieces", "u1", 16), ("score", "<i2"), ("result", "u1"), ("side", "u1")])


def features(records):
    n = len(records)
    bits = np.unpackbits(np.ascontiguousarray(records["occupied"]).view(np.uint8).reshape(n, 8), axis=1, bitorder="little")
    rows, squares = np.nonzero(bits)
    nibbles = np.stack([records["pieces"] & 15, records["pieces"] >> 4], axis=2).reshape(n, 32)
    counts = bits.sum(1)
    starts = np.concatenate([[0], np.cumsum(counts)[:-1]]).astype(np.int64)
    slot = np.arange(len(rows)) - starts[rows]
    piece = nibbles[rows, slot].astype(np.int64)
    color, kind = piece // 6, piece % 6
    white = (color * 6 + kind) * 64 + squares
    black = ((1 - color) * 6 + kind) * 64 + (squares ^ 56)
    wi = np.full((n, 32), 768, dtype=np.int64)
    bi = np.full((n, 32), 768, dtype=np.int64)
    wi[rows, slot] = white
    bi[rows, slot] = black
    return wi, bi


if len(sys.argv) < 3:
    sys.exit("usage: train_nnue.py <out.nnue> <data dir> [hidden] [epochs] [lambda]")
OUT, DATA = sys.argv[1], sys.argv[2]
HL = int(sys.argv[3]) if len(sys.argv) > 3 else 256
EPOCHS = float(sys.argv[4]) if len(sys.argv) > 4 else 12
EVERY = 1000
LAMBDA = float(sys.argv[5]) if len(sys.argv) > 5 else 1.0
BATCH, SCALE, QA, QB, BUCKETS = 16384, 400.0, 255, 64, 8
dev = torch.device("mps" if torch.backends.mps.is_available() else "cuda" if torch.cuda.is_available() else "cpu")

records = np.concatenate([np.fromfile(p, dtype=RECORD) for p in sorted(glob.glob(os.path.join(DATA, "*.bin")))])
rng = np.random.default_rng(1)
records = records[rng.permutation(len(records))]
valid, train = records[:100000], records[100000:]
print(f"{len(train)} positions, HL {HL}", flush=True)


class Net(torch.nn.Module):
    def __init__(self):
        super().__init__()
        self.ft = torch.nn.Embedding(769, HL, padding_idx=768)
        torch.nn.init.normal_(self.ft.weight, std=0.05)
        with torch.no_grad(): self.ft.weight[768].zero_()
        self.bias = torch.nn.Parameter(torch.zeros(HL))
        self.out = torch.nn.Linear(2 * HL, BUCKETS)

    def forward(self, wi, bi, stm, bucket):
        w = self.ft(wi).sum(1) + self.bias
        b = self.ft(bi).sum(1) + self.bias
        s = stm.unsqueeze(1)
        x = torch.cat([w * (1 - s) + b * s, b * (1 - s) + w * s], 1)
        return self.out(torch.clamp(x, 0, 1) ** 2).gather(1, bucket.unsqueeze(1)).squeeze(1)


def batch(rec):
    wi, bi = features(rec)
    stm = rec["side"].astype(np.float32)
    sign = 1 - 2 * stm
    score = rec["score"].astype(np.float32) * sign
    result = rec["result"].astype(np.float32) / 2
    result = np.where(stm == 1, 1 - result, result)
    bucket = np.minimum((np.unpackbits(np.ascontiguousarray(rec["occupied"]).view(np.uint8).reshape(-1, 8), axis=1).sum(1).astype(np.int64) - 2) // 4, BUCKETS - 1)
    target = LAMBDA / (1 + np.exp(-score / SCALE)) + (1 - LAMBDA) * result
    return [torch.from_numpy(a).to(dev) for a in (wi, bi, stm, bucket, target.astype(np.float32))]


def producer(q, steps):
    for step in range(steps):
        i = (step * BATCH) % (len(train) - BATCH)
        q.put(batch(train[i:i + BATCH]))
    q.put(None)


net = Net().to(dev)
opt = torch.optim.AdamW(net.parameters(), lr=1e-3, weight_decay=0)
steps = int(EPOCHS * len(train) / BATCH)
sched = torch.optim.lr_scheduler.LambdaLR(opt, lambda s: 0.5 * (1 + math.cos(math.pi * s / steps)) * 0.99 + 0.01)
q = queue.Queue(maxsize=8)
threading.Thread(target=producer, args=(q, steps), daemon=True).start()
vb = batch(valid)
start, step, running = time.time(), 0, 0.0
while (b := q.get()) is not None:
    *inputs, target = b
    loss = ((torch.sigmoid(net(*inputs)) - target) ** 2).mean()
    opt.zero_grad(); loss.backward(); opt.step(); sched.step()
    with torch.no_grad():
        net.out.weight.clamp_(-127 / QB, 127 / QB)
    running += loss.item() if step % 50 == 0 else 0
    step += 1
    if step % EVERY == 0:
        with torch.no_grad():
            vl = ((torch.sigmoid(net(*vb[:4])) - vb[4]) ** 2).mean().item()
        print(f"step {step}/{steps} train {running / (EVERY // 50):.5f} valid {vl:.5f} {time.time() - start:.0f}s", flush=True)
        running = 0.0
        torch.save(net.state_dict(), OUT + ".pt")
torch.save(net.state_dict(), OUT + ".pt")

ft = torch.round(net.ft.weight[:768].detach().cpu() * QA).to(torch.int16).numpy()
fb = torch.round(net.bias.detach().cpu() * QA).to(torch.int16).numpy()
ow = torch.round(net.out.weight.detach().cpu().flatten() * QB).to(torch.int16).numpy()
ob = torch.round(net.out.bias.detach().cpu() * QA * QB).to(torch.int32).numpy()
with open(OUT, "wb") as f:
    f.write(ft.tobytes()); f.write(fb.tobytes()); f.write(ow.tobytes()); f.write(ob.tobytes())
print("wrote", OUT)
