#ifndef __KALMANFILTER_H 
#define __KALMANFILTER_H 

typedef struct{
	float angle;            //角度
	float bias;             //零漂
	float P[2][2];          //协方差
}Kalman_Out;

typedef struct{
	float Q_angle;          //陀螺仪角度积分的过程噪声
	float Q_bias;           //陀螺仪零漂的过程噪声
	float R_measure;        //加速度计的测量噪声
}Kalman_Noise;       
void Kalman_Init(Kalman_Out *kf,float initialAccAngle);
float Kalman_Update(Kalman_Out *kf,Kalman_Noise *kn,float accAngle,float gyroRate,float dt);
float Get_InitialAccPitch(void);
float Get_InitialAccRoll(void);
float KalmanFilter_Pitch(Kalman_Out *kf, Kalman_Noise *kn,float dt);
float KalmanFilter_Roll(Kalman_Out *kf, Kalman_Noise *kn,float dt);
#endif
