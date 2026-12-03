//---------------卡尔曼滤波优化角度步骤---------------//
/*
函数名中的Angle=Pitch/Row
--1.在主函数设置噪声超参数
--2.在主函数调用Get_InitialAccAngle()函数得到得到加速度计测得的第一个角度
--3.在主函数调用Kalman_Init()函数初始化
--4.在主函数while循环中调用KalmanFilter_Angle()函数进行迭代得到卡尔曼滤波优化后的角度

*/

//#include "stm32f10x.h"
//#include "KalmanFilter.h"
//#include "MPU6050_DMA.h"
//#include "Math.h"
//#include "Delay.h"

//extern int16_t AX,AY,AZ,GX,GY,GZ;
//extern volatile float Acc_Pitch;		 //加速度计测得俯仰角角度
//extern volatile float Acc_Roll;			//加速度计测得横滚角角度
//static float pitch;				
//static float roll;

//extern Kalman_Out kf_Pitch;
//extern Kalman_Out kf_Roll;


//static float realRate;				//真实角速度 
//static float p_temp[2][2];         //存放协方差数据的中间数值变量
//static float error_AG;             //加速度计测得角度与陀螺仪推算的角度差值，代表观测值与先验估计的差值
//static float K0,K1;                //角度的卡尔曼增益，零漂的卡尔曼增益

///**
//  * @brief  得到加速度计测得的第一个俯仰角
//  * @param  无
//  * @retval 加速度计测得的第一个俯仰角
//  */
//float Get_InitialAccPitch()
//{
//	MPU6050_DMA_ReadStart();
//	while(MPU6050_DMA_DataReady()==0);
//	MPU6050_DMA_GetData(&AX,&AY,&AZ,&GX,&GY,&GZ);
//	Acc_Pitch=(-atan2(AY,AZ) / 3.14159*180);
//	return Acc_Pitch;
//}

///**
//  * @brief  得到加速度计测得的第一个横滚角
//  * @param  无
//  * @retval 加速度计测得的第一个横滚角
//  */
//float Get_InitialAccRoll()
//{
//	MPU6050_DMA_ReadStart();
//	while(MPU6050_DMA_DataReady()==0);
//	MPU6050_DMA_GetData(&AX,&AY,&AZ,&GX,&GY,&GZ);	
//	Acc_Roll=(-atan2(AX,AZ) / 3.14159*180);
//	return Acc_Roll;
//}
///**
//  * @brief  卡尔曼滤波优化初始化函数
//  * @param  kf    卡尔曼滤波迭代变量结构体
//  * @param  initialAccAngle    第一次加速度计测得的角度    		
//  * @retval 无
//  */
//void Kalman_Init(Kalman_Out *kf,float initialAccAngle)
//{
//	kf->angle=initialAccAngle;                        //将第一个后验估计角度初始化为第一次加速度计测得角度
//	kf->P[0][0]=1.0f;                                 //将第一个先验估计协方差初始化为单位矩阵
//	kf->P[0][1]=0.0f;
//	kf->P[1][0]=0.0f;
//	kf->P[1][1]=1.0f;
//}

///**
//  * @brief  卡尔曼滤波迭代函数
//  * @param  kf    卡尔曼迭代变量结构体
//  * @param  kn	  卡尔曼噪声变量结构体
//  * @param  accAngle    加速度计测得角度，即观测值
//  * @param  gyroRate    陀螺仪测得角速度
//  * @param  dt    迭代时间，即每次调用卡尔曼迭代函数的间隔时间
//  * @retval kf->angle    卡尔曼滤波估计的最优结果，这里是卡尔曼滤波后的后验估计角度
//  */
//float Kalman_Update(Kalman_Out *kf,Kalman_Noise *kn,float accAngle,float gyroRate,float dt)
//{
//			/*----预测----*/
//	realRate = gyroRate - kf->bias;        //真实角速度=陀螺仪测得角速度-零漂
//	kf->angle += realRate*dt;              //先验估计角度=上一次后验估计角度+真实角速度*间隔时间
//	
//	//将上次的后验误差协方差矩阵存放在中间矩阵中//
//	p_temp[0][0]=kf->P[0][0];              
//	p_temp[0][1]=kf->P[0][1];
//	p_temp[1][0]=kf->P[1][0];
//	p_temp[1][1]=kf->P[1][1];
//	
//	//根据上一次的后验误差协方差矩阵更新协方差矩阵为先验误差协方差矩阵//
//	kf->P[0][0]=p_temp[0][0]-p_temp[1][0]*dt-p_temp[0][1]*dt+p_temp[1][1]*dt*dt+kn->Q_angle;
//	kf->P[0][1]=p_temp[0][1]-p_temp[1][1]*dt;
//	kf->P[1][0]=p_temp[1][0]-p_temp[1][1]*dt;
//	kf->P[1][1]=p_temp[1][1]+kn->Q_bias;
//	
//	
//			/*----校正----*/
//	//计算观测值与先验估计值的差值//
//	error_AG=accAngle-kf->angle;
//	
//	//计算卡尔曼增益//
//	K0=kf->P[0][0]/(kf->P[0][0]+kn->R_measure);
//	K1=kf->P[1][0]/(kf->P[0][0]+kn->R_measure);
//	
//	//计算角度与零漂的后验估计//
//	kf->angle += K0*error_AG;
//	kf->bias += K1*error_AG;
//	
//	//将本次的先验误差协方差矩阵保存在中间矩阵中//
//	p_temp[0][0]=kf->P[0][0];
//	p_temp[0][1]=kf->P[0][1];
//	p_temp[1][0]=kf->P[1][0];
//	p_temp[1][1]=kf->P[1][1];
//	
//	//根据本次的先验误差协方差矩阵更新协方差矩阵为本次的后验误差协方差矩阵//
//	kf->P[0][0]=(1-K0)*p_temp[0][0];
//	kf->P[0][1]=(1-K0)*p_temp[0][1];
//	kf->P[1][0]=p_temp[1][0]-(K1*p_temp[0][0]);
//	kf->P[1][1]=p_temp[1][1]-(K1*p_temp[0][1]);	
//	
//	return kf->angle;
//}

///**
//  * @brief  卡尔曼滤波优化俯仰角的函数
//  * @param  kf    俯仰角的卡尔曼迭代变量结构体
//  * @param  kn	  俯仰角的卡尔曼噪声变量结构体
//  * @param  dt    迭代时间，即每次调用卡尔曼迭代函数的间隔时间
//  * @retval pitch    	卡尔曼滤波估计的俯仰角最优结果
//  */
//float KalmanFilter_Pitch(Kalman_Out *kf, Kalman_Noise *kn,float dt)
//{
//	Acc_Pitch=(-atan2(AY,AZ) / 3.14159*180);
//	pitch=Kalman_Update(kf,kn,Acc_Pitch,-GX/32768.0f*2000.0f,dt);
//	return pitch;
//}

///**
//  * @brief  卡尔曼滤波优化横滚角的函数
//  * @param  kf    横滚角的卡尔曼迭代变量结构体
//  * @param  kn	  横滚角的卡尔曼噪声变量结构体
//  * @param  dt    迭代时间，即每次调用卡尔曼迭代函数的间隔时间
//  * @retval pitch    	卡尔曼滤波估计的横滚角最优结果
//  */
//float KalmanFilter_Roll(Kalman_Out *kf, Kalman_Noise *kn,float dt)
//{
//	Acc_Roll=(-atan2(AX,AZ) / 3.14159*180);
//	roll=Kalman_Update(kf,kn,Acc_Roll,-GY/32768.0f*2000.0f,dt);
//	return roll;
//}
