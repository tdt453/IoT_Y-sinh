import numpy as np
import scipy.io as sio
from sklearn.model_selection import train_test_split
from tensorflow.keras.models import Model
from tensorflow.keras.layers import Input, Conv1D, MaxPooling1D, Flatten, Dense, Dropout
import tensorflow as tf
import gc # Thư viện dọn rác bộ nhớ

print("=== BƯỚC 1 & 2: ĐỌC VÀ CẮT DỮ LIỆU TỪ PART 1 ĐẾN PART 7 ===")

window_size = 250 # Cắt mỗi đoạn 2 giây (125Hz * 2s = 250 mẫu)
step_size = 125   # Trượt đi 1 giây mỗi lần cắt

X_features = []
y_bp = []
y_class = []

# Đặt giới hạn số lượng bệnh nhân (record) đọc trong mỗi file để tránh Tràn RAM
MAX_RECORDS_PER_FILE = 50 

# Vòng lặp tự động đọc từ part_1.mat đến part_7.mat
for file_idx in range(1, 8):
    file_name = f'part_{file_idx}.mat'
    print(f"\n[+] Đang mở {file_name}...")
    
    try:
        mat_data = sio.loadmat(file_name)
        num_records_in_file = mat_data['p'].shape[1]
        
        # Chốt số lượng record sẽ đọc
        records_to_read = min(MAX_RECORDS_PER_FILE, num_records_in_file)
        print(f"    -> Tìm thấy {num_records_in_file} records. Sẽ trích xuất {records_to_read} records.")
        
        for record_idx in range(records_to_read):
            data = mat_data['p'][0, record_idx]
            
            # Đảm bảo record này có đủ 3 kênh tín hiệu
            if data.shape[0] < 3:
                continue
                
            ppg_signal = data[0, :]
            abp_signal = data[1, :]
            ecg_signal = data[2, :]
            
            # Bắt đầu cắt cửa sổ cho record hiện tại
            for i in range(0, len(ecg_signal) - window_size, step_size):
                ecg_window = ecg_signal[i : i + window_size]
                ppg_window = ppg_signal[i : i + window_size]
                abp_window = abp_signal[i : i + window_size]
                
                # Ghép ECG và PPG thành ma trận 2 cột (250, 2)
                feature_matrix = np.column_stack((ecg_window, ppg_window))
                
                # Trích xuất nhãn Huyết áp
                sys_bp = np.max(abp_window) 
                dia_bp = np.min(abp_window) 
                
                # Lọc bỏ nhiễu vô lý
                if sys_bp > 200 or sys_bp < 80 or dia_bp > 130 or dia_bp < 50:
                    continue
                    
                # Trích xuất nhãn Cảnh báo
                is_abnormal = 1 if (sys_bp > 140 or sys_bp < 90) else 0

                X_features.append(feature_matrix)
                y_bp.append([sys_bp, dia_bp])
                y_class.append(is_abnormal)
                
        # Dọn rác bộ nhớ sau khi đọc xong 1 file để tránh đầy RAM
        del mat_data
        gc.collect() 
        
    except FileNotFoundError:
        print(f"    [!] Cảnh báo: Không tìm thấy {file_name} trong thư mục. Bỏ qua...")
    except Exception as e:
        print(f"    [!] Lỗi khi đọc {file_name}: {e}")

X = np.array(X_features)
y_bp = np.array(y_bp)
y_class = np.array(y_class)

print(f"\n=> TỔNG KẾT: Thu thập thành công {len(X)} cửa sổ dữ liệu hợp lệ từ các file!")

# Chia tập Train / Test
X_train, X_test, y_bp_train, y_bp_test, y_class_train, y_class_test = train_test_split(
    X, y_bp, y_class, test_size=0.2, random_state=42
)

print("\n=== BƯỚC 4: XÂY DỰNG VÀ HUẤN LUYỆN MÔ HÌNH ===")

input_layer = Input(shape=(250, 2), name='ecg_ppg_input')

x = Conv1D(filters=32, kernel_size=5, activation='relu')(input_layer)
x = MaxPooling1D(pool_size=2)(x)
x = Conv1D(filters=64, kernel_size=3, activation='relu')(x)
x = MaxPooling1D(pool_size=2)(x)
x = Flatten()(x)
shared_features = Dense(64, activation='relu')(x)

b1 = Dense(32, activation='relu')(shared_features)
b1 = Dropout(0.2)(b1)
out_class = Dense(1, activation='sigmoid', name='alert_out')(b1)

b2 = Dense(32, activation='relu')(shared_features)
out_bp = Dense(2, activation='linear', name='bp_out')(b2)

model = Model(inputs=input_layer, outputs=[out_class, out_bp])

model.compile(
    optimizer='adam',
    loss={'alert_out': 'binary_crossentropy', 'bp_out': 'mse'},
    metrics={'alert_out': 'accuracy', 'bp_out': 'mae'}
)

# Để batch_size = 128 (hoặc 256) để train nhanh hơn với dữ liệu lớn
history = model.fit(
    X_train, 
    {'alert_out': y_class_train, 'bp_out': y_bp_train},
    validation_data=(X_test, {'alert_out': y_class_test, 'bp_out': y_bp_test}),
    epochs=30, 
    batch_size=128
)

print("\n=== BƯỚC 5: ÉP CÂN AI (QUANTIZATION INT8) CHO STM32F411 ===")

# 1. Hàm cấp dữ liệu mẫu để AI hiệu chuẩn ép kiểu
def representative_dataset():
    for i in range(100):
        sample = X_train[i:i+1].astype(np.float32)
        yield [sample]

# 2. Gọi bộ chuyển đổi
converter = tf.lite.TFLiteConverter.from_keras_model(model)
converter.optimizations = [tf.lite.Optimize.DEFAULT]
converter.representative_dataset = representative_dataset

# 3. Ép TẤT CẢ phép toán thành số nguyên INT8
converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]

# 4. Giữ nguyên đầu vào/đầu ra là Float32 để dễ lập trình C
converter.inference_input_type = tf.float32
converter.inference_output_type = tf.float32

print("Đang ép kiểu dữ liệu INT8 (Quá trình này mất khoảng 10 - 20 giây)...")
tflite_quant_model = converter.convert()

file_name = 'stm32_bp_model_quantized.tflite'
with open(file_name, 'wb') as f:
    f.write(tflite_quant_model)

print(f"-> HOÀN TẤT! Đã ép cân thành công file: {file_name}")
print("-> Kích thước file bây giờ đã thu nhỏ 4 lần. Sẵn sàng nạp vào STM32F411!")