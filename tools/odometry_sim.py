"""里程計誤差的蒙地卡羅估算：離開水站走了一段路後，「記得的位置」會差多少。

    python tools/odometry_sim.py

誤差參數都是假設值（不是實測），裝好硬體量到自己的數字後改下面再跑一次。
"""
import math
import random

TRACK_CM = 12.0          # 輪距
SPIN_EVERY_CM = 300      # 每走這麼遠原地轉一整圈（掃 IR、開心轉圈）
TRIALS = 2000


def run(total_cm, gyro_scale_err, use_gyro=True):
    dist_scale = random.gauss(0, 0.02)       # 輪徑/地面造成的距離比例誤差
    wheel_diff = random.gauss(0, 0.005)      # 左右輪徑差（只有沒陀螺儀時影響方向）
    gyro_scale = random.uniform(-gyro_scale_err, gyro_scale_err)
    gyro_bias = random.gauss(0, 0.05)        # 移動中殘留零點誤差 °/s
    track_err = random.gauss(0, 0.02)        # 沒陀螺儀時，用輪差算轉角的比例誤差

    true = [0.0, 0.0, 0.0]
    est = [0.0, 0.0, 0.0]
    done, next_spin = 0.0, SPIN_EVERY_CM

    def move(dist, turn):
        for pose, d, t in ((true, dist, turn), (est, None, None)):
            if pose is est:
                d = dist * (1 + dist_scale + random.gauss(0, 0.03))
                if use_gyro:
                    seconds = abs(turn) / 46 + dist / 20
                    t = turn * (1 + gyro_scale) + gyro_bias * seconds + random.gauss(0, 0.3)
                else:
                    drift = math.degrees(dist * wheel_diff / TRACK_CM)
                    t = turn * (1 + track_err) + drift + random.gauss(0, 1.0)
            mid = math.radians(pose[2] + t / 2)
            pose[0] += d * math.cos(mid)
            pose[1] += d * math.sin(mid)
            pose[2] += t

    while done < total_cm:
        move(0, random.gauss(0, 60))
        hop = random.uniform(6, 23)
        move(hop, 0)
        done += hop
        if done >= next_spin:
            move(0, 360)
            next_spin += SPIN_EVERY_CM
    return math.hypot(true[0] - est[0], true[1] - est[1])


def main():
    random.seed(1)
    cases = [("編碼器+陀螺儀（有校正 ±1%）", 0.01, True),
             ("編碼器+陀螺儀（沒校正 ±3%）", 0.03, True),
             ("只有編碼器", 0.0, False)]
    print("位置誤差 cm（中位數 / 95% 的情況在此以內）")
    for name, err, gyro in cases:
        cells = []
        for metres in (3, 10, 30):
            xs = sorted(run(metres * 100, err, gyro) for _ in range(TRIALS))
            cells.append(f"{metres:>2} m: {xs[TRIALS // 2]:4.0f} / {xs[int(TRIALS * 0.95)]:4.0f}")
        print(f"  {name:<22} " + "   ".join(cells))


if __name__ == "__main__":
    main()
