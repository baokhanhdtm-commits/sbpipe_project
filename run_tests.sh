#!/usr/bin/env bash
export LC_ALL=C
cd -- "$(dirname -- "$0")" || exit 1

# 1. Bien dich driver chuan, driver doi chung va bo kiem thu
make -C driver || { echo "Loi build driver/sbpipe.ko" >&2; exit 1; }
make -C faulty || { echo "Loi build faulty/sbpipe_faulty.ko" >&2; exit 1; }
make -C tests  || { echo "Loi build tests/" >&2; exit 1; }

# 2. Kiem tra moi truong sach & cai dat dọn dep tu dong khi thoat
for res in /sys/module/sbpipe /sys/module/sbpipe_faulty /dev/sbpipe0 /dev/sbpipe1 /sys/class/sbpipe; do
    if [[ -e $res || -L $res ]]; then
        echo "Con sot tai nguyen cu: $res" >&2
        exit 1
    fi
done

sudo -v || { echo "Khong xac thuc duoc quyen sudo" >&2; exit 1; }

loaded_mod=''
cleanup() {
    if [[ -n $loaded_mod && -d /sys/module/$loaded_mod ]]; then
        sudo rmmod "$loaded_mod" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT INT TERM

log_dir="$PWD/logs/run-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$log_dir/standard" "$log_dir/faulty" || exit 1

# 3. Luu moc dmesg truoc khi kiem thu
sudo ./tests/DD03 start "$log_dir" || exit 1

# 4. Chay hai pha doi chung: standard (driver chuan) va faulty (driver co y gay loi)
default_cap_result=FAIL
standard_result=PASS
faulty_result=FAIL
fault_detected=0
fault_tests=''

for phase in standard faulty; do
    # Kiem tra capacity mac dinh = 4096 khi nap khong tham so
    if [[ $phase == standard ]]; then
        loaded_mod=sbpipe
        sudo insmod driver/sbpipe.ko || exit 1
        actual_cap=$(cat /sys/module/sbpipe/parameters/capacity 2>/dev/null)
        [[ $actual_cap == 4096 ]] && default_cap_result=PASS || standard_result=FAIL
        sudo rmmod sbpipe || exit 1
        loaded_mod=''
    fi

    for test in HV01 HV02 HV03 HV04 HV05 HV06 HV07 HV08 HV09 HV10 HV11 DD01 DD02; do
        echo "Dang chay [$phase] $test ..."
        log_file="$log_dir/$phase/$test.log"

        # Nap module (DD02 chi phan tich log nen khong nap module)
        if [[ $test != DD02 ]]; then
            cap=64
            [[ $test == DD01 ]] && cap=4096
            if [[ $phase == standard ]]; then
                loaded_mod=sbpipe
                sudo insmod driver/sbpipe.ko capacity="$cap" || exit 1
            else
                loaded_mod=sbpipe_faulty
                sudo insmod faulty/sbpipe_faulty.ko capacity="$cap" || exit 1
            fi
        fi

        # Thuc thi ca kiem thu va ghi log
        case "$test" in
            HV11) sudo timeout 15s ./tests/HV11 "$loaded_mod" > "$log_file" 2>&1 ;;
            DD01) sudo timeout 120s ./tests/DD01 > "$log_file" 2>&1 ;;
            DD02) timeout 10s ./tests/DD02 "$log_dir/$phase" > "$log_file" 2>&1 ;;
            *)    sudo timeout 20s "./tests/$test" > "$log_file" 2>&1 ;;
        esac
        rc=$?
        printf '\nMa thoat = %d\n' "$rc" >> "$log_file"

        # Go module sau moi ca test (HV11 tu go module trong code C)
        if [[ -n $loaded_mod ]]; then
            if [[ -d /sys/module/$loaded_mod ]]; then
                [[ $test == HV11 && $rc -eq 0 ]] && rc=2
                sudo rmmod "$loaded_mod" || exit 1
            fi
            loaded_mod=''
        fi

        # Phan loai ket qua
        if [[ $rc -eq 0 ]]; then
            res=PASS          # Chương trình trả 0
        elif [[ $phase == faulty && $test == DD01 && $rc -eq 1 ]]; then
            # Loi sudo cung co the tra ma 1. Chi chap nhan mot ket luan sai lech du lieu.
            if grep -Fxq '[DD01] FAIL - Sai lech du lieu' "$log_file" &&
               [[ $(grep -Fc '[DD01]' "$log_file") -eq 1 ]]; then
                res=FAIL      # Đã xác nhận sai dữ liệu
            else
                res=ERROR     # Thiếu hoặc lặp kết luận
            fi
        elif [[ $rc -eq 1 ]]; then
            res=FAIL          # Ca khác trả mã 1
        else
            res=ERROR         # Gồm cả lỗi hết thời gian
        fi
        printf '%-10s %-8s %s (ma thoat %d)\n' "$phase" "$test" "$res" "$rc" >> "$log_dir/results.txt"

        if [[ $phase == standard ]]; then
            [[ $res == PASS ]] || standard_result=FAIL
        else
            if [[ $test == DD01 ]]; then
                if [[ $res == FAIL ]]; then
                    fault_detected=1
                    fault_tests="${fault_tests:+$fault_tests,}$test"
                fi
            elif [[ $test == HV06 && $res == FAIL ]]; then
                fault_tests="${fault_tests:+$fault_tests,}$test"
            elif [[ $res != PASS ]]; then
                fault_detected=0
                break
            fi
        fi
    done
done

(( fault_detected )) && faulty_result="DETECTED ($fault_tests)"

# 5. Kiem tra kernel log cuoi luot (DD03) & in bao cao tong hop
dmesg_result=FAIL
sudo ./tests/DD03 finish "$log_dir" > "$log_dir/DD03.log" 2>&1
rc_dmesg=$?
printf '\nMa thoat = %d\n' "$rc_dmesg" >> "$log_dir/DD03.log"
[[ $rc_dmesg -eq 0 ]] && dmesg_result=PASS

{
    printf '========== KET QUA KIEM THU SBPIPE ==========\n'
    printf 'Thu muc log : %s\n\n' "$log_dir"
    printf '%-10s %-12s %s\n' TEST STANDARD FAULTY
    for test in HV01 HV02 HV03 HV04 HV05 HV06 HV07 HV08 HV09 HV10 HV11 DD01 DD02; do
        s=$(awk -v t="$test" '$1=="standard" && $2==t {print $3}' "$log_dir/results.txt")
        f=$(awk -v t="$test" '$1=="faulty"   && $2==t {print $3}' "$log_dir/results.txt")
        printf '%-10s %-12s %s\n' "$test" "${s:-N/A}" "${f:-N/A}"
    done
    printf '\nDEFAULT_CAP : %s\n' "$default_cap_result"
    printf 'STANDARD    : %s\n' "$standard_result"
    printf 'FAULTY      : %s\n' "$faulty_result"
    printf 'DD03        : %s\n' "$dmesg_result"

    if [[ $default_cap_result == PASS && $standard_result == PASS &&
          $faulty_result == DETECTED* && $dmesg_result == PASS ]]; then
        printf '\n[OVERALL] PASS\n'
    else
        printf '\n[OVERALL] FAIL\n'
    fi
} | tee "$log_dir/summary.log"

grep -Fxq '[OVERALL] PASS' "$log_dir/summary.log"