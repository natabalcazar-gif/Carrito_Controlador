#include <stdio.h>
#include "pico/stdlib.h"
//libreria que permite acceder a los pines de la placa
#include "hardware/gpio.h"
//liberia para el pwm
#include "hardware/pwm.h"
//libreria para calculos matematicos
#include <math.h>
//libreria para uso de el reloj de la raspberry
#include "pico/time.h"

//libreria para el uso de los dos cores de la raspberry
#include "pico/multicore.h"

//Definimos los parametros del robot como macros
#define PI 3.141592653589793
#define DEG2RAD(deg) ((deg) * PI / 180.0) //Conversion a radianes
#define RPM_M1 730 //max velocidad de los motores
#define RPM_M2 760

//PIN de habilitacion de Driver
#define Habi_PIN 20

//Motores
//---Motor1
#define MOTOR1_PIN 13 // GPIO pin connected to the DC motor
#define MOTOR1_IN2 18  // GPIO pin connected to the DC motor CCW        
#define MOTOR1_IN1 19  // GPIO pin connected to the DC motor CW          

//---Motor2
#define MOTOR2_PIN 11 // GPIO pin connected to the DC motor
#define MOTOR2_IN2 12  // GPIO pin connected to the DC motor CCW        
#define MOTOR2_IN1 21  // GPIO pin connected to the DC motor CW         


// GPIO pins for encoder
//========Encoder 1======///
const uint ENCODER1_A_PIN = 9; // Encoder A signal
const uint ENCODER1_B_PIN = 8; // Encoder B signal

// Variable para contar los ticks del encoder
volatile int32_t encoder1_ticks = 0; // Store the number of encoder tick

//========Encoder 2======///
const uint ENCODER2_A_PIN = 2; // Encoder A signal
const uint ENCODER2_B_PIN = 3; // Encoder B signal

// Variable para contar los ticks del encoder
volatile int32_t encoder2_ticks = 0; // Store the number of encoder tick


void encoder_a_irq_handler(uint gpio, uint32_t events) {
    // Read both encoder A and B pins--> true(1)=alto; false(0)=bajo
    bool encoder1_a = gpio_get(ENCODER1_A_PIN);
    bool encoder1_b = gpio_get(ENCODER1_B_PIN);

    if (gpio == ENCODER1_A_PIN) { //verificar que señal fue causada por el pin A
        if ((encoder1_a && !encoder1_b) || (!encoder1_a && encoder1_b)) {
            encoder1_ticks++;  // Forward direction
        } else {
            encoder1_ticks--;  // Reverse direction
        }
    } else { //si el evento viene de B y se invierte el conteo
        if ((encoder1_a && !encoder1_b) || (!encoder1_a && encoder1_b)) {
            encoder1_ticks--;  // Forward direction
        } else {
            encoder1_ticks++;  // Reverse direction
        }
    }
   
}

// === Handler específico de Core 1 para encoder 2 === //
void core1_encoder2_handler(uint gpio, uint32_t events) {
    bool encoder2_a = gpio_get(ENCODER2_A_PIN);
    bool encoder2_b = gpio_get(ENCODER2_B_PIN);

    if (gpio == ENCODER2_A_PIN) {
        if ((encoder2_a && !encoder2_b) || (!encoder2_a && encoder2_b)) {
            encoder2_ticks++;
        } else {
            encoder2_ticks--;
        }
    } else if (gpio == ENCODER2_B_PIN) {
        if ((encoder2_a && !encoder2_b) || (!encoder2_a && encoder2_b)) {
            encoder2_ticks--;
        } else {
            encoder2_ticks++;
        }
    }
}

// =========== CORE 1: Manejo encoder 2 ============ //
void core1_main() {
    // Configura el encoder 2 en este core
    gpio_set_irq_enabled_with_callback(ENCODER2_A_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, &core1_encoder2_handler);
    gpio_set_irq_enabled_with_callback(ENCODER2_B_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true,&core1_encoder2_handler);

    while (true) {
    
        tight_loop_contents(); // mantiene ocupado sin consumir CPU innecesaria
    }
}


// Function to initialize the encoder
void init_encoder() {
    // Initialize the GPIO pins connected to the encoder
    //==Encoder1===//
    gpio_init(ENCODER1_A_PIN);
    gpio_set_dir(ENCODER1_A_PIN, GPIO_IN);
    gpio_pull_up(ENCODER1_A_PIN);
    // Initialize the GPIO pins connected to the encoder
    gpio_init(ENCODER1_B_PIN);
    gpio_set_dir(ENCODER1_B_PIN, GPIO_IN);
    gpio_pull_up(ENCODER1_B_PIN);

    //==Encoder2===//
    gpio_init(ENCODER2_A_PIN);
    gpio_set_dir(ENCODER2_A_PIN, GPIO_IN);
    gpio_pull_up(ENCODER2_A_PIN);
    // Initialize the GPIO pins connected to the encoder
    gpio_init(ENCODER2_B_PIN);
    gpio_set_dir(ENCODER2_B_PIN, GPIO_IN);
    gpio_pull_up(ENCODER2_B_PIN);

    
    // Attach interrupt on encoder A pin (rising and falling edge)---> esta resolucion es x4 : subida y bajada de A y B 
    //solo una vez se registra el callback global
    gpio_set_irq_enabled_with_callback(ENCODER1_A_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, &encoder_a_irq_handler);

    //habilitando las demas interrupciones sin volver a registrar el callback
    gpio_set_irq_enabled(ENCODER1_B_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);

}

// Function to get the current encoder tick count
int32_t get_encoder1_ticks() {
    return encoder1_ticks; //leer los ticks del encoder 1 
}

// Function to get the current encoder tick count
int32_t get_encoder2_ticks() {
    return encoder2_ticks; //leer los ticks del encoder 2 
}

uint slice_num; //para el motor 1 --> debo declararlo afuera del main para poder usarlo en la fn 
uint slice_num_2; //para el motor 2


//vamos a multiplicar el wrap por el valor de la señal de control que calculamos para cda motor
//====MOTOR1======//
void motor1_forward(float pwm_val) { //sentido horario (CW)
    gpio_put(MOTOR1_IN1, 0); 
    gpio_put(MOTOR1_IN2, 1);
    // increase speed to half (50% duty cycle)
    pwm_set_chan_level(slice_num, pwm_gpio_to_channel(MOTOR1_PIN),12499*pwm_val);
}

void motor1_reverse(float pwm_val) { //sentido antihorario (CCW)
    gpio_put(MOTOR1_IN1, 1);
    gpio_put(MOTOR1_IN2, 0);
    pwm_set_chan_level(slice_num, pwm_gpio_to_channel(MOTOR1_PIN), 12499*pwm_val); 
}

void motor1_stop() {
    gpio_put(MOTOR1_IN1, 0);
    gpio_put(MOTOR1_IN2, 0);
    pwm_set_chan_level(slice_num, pwm_gpio_to_channel(MOTOR1_PIN), 0); // sin velocidad
}

//====MOTOR2======//
void motor2_forward(float pwm_val) { //sentido horario (CW)
    gpio_put(MOTOR2_IN1, 0); 
    gpio_put(MOTOR2_IN2, 1);
    // increase speed to half (50% duty cycle)
    pwm_set_chan_level(slice_num_2, pwm_gpio_to_channel(MOTOR2_PIN), 12499*pwm_val);
}

void motor2_reverse(float pwm_val) {
    gpio_put(MOTOR2_IN1, 1);//sentido antihorario (CCW)
    gpio_put(MOTOR2_IN2, 0);
    pwm_set_chan_level(slice_num_2, pwm_gpio_to_channel(MOTOR2_PIN),12499*pwm_val); 
}

void motor2_stop() {
    gpio_put(MOTOR2_IN1, 0);
    gpio_put(MOTOR2_IN2, 0);
    pwm_set_chan_level(slice_num_2, pwm_gpio_to_channel(MOTOR2_PIN), 0); // sin velocidad
}

//para la cinematica directa ahora debo convertir los ticks del encoder a grados para calcular las coordenadas
float ticks_to_degrees_encoder(int32_t ticks_CD) {
    const int CPR = 12;
    const float Gear_Ratio = 31;
    float ticks_per_revolution = CPR * Gear_Ratio;
    return (ticks_CD * 360.0f) / ticks_per_revolution;
}

float velocidad_objetiva_M1;
float Set_point_M1(float velocidad_objetiva_m1){
    float velocidad_objetiva_porcentaje_m1= velocidad_objetiva_m1/RPM_M1;//valor del set point en porcentaje
    return(velocidad_objetiva_porcentaje_m1);
}

float velocidad_objetiva_M2;
float Set_point_M2(float velocidad_objetiva_m2){
    float velocidad_objetiva_porcentaje_m2= velocidad_objetiva_m2/RPM_M2;//valor del set point en porcentaje
    return(velocidad_objetiva_porcentaje_m2);
}

//Parametros para el controlador
//velocidad motores
float velocidad_m1= 0;
float velocidad_m2= 0;
//velocidad de los motores en porcentaje
float velocidad_m1_porcen= 0;
float velocidad_m2_porcen= 0;
//error actual
float error_actual_m1= 0;
float error_actual_m2= 0;
//error anterior
float error_anterior_m1= 0;
float error_anterior_m2= 0;
//señal de control anterior
float U_anterior_m1=0;
float U_anterior_m2=0;




float Controlador_m1(float error_actual_m1, float error_anterior_m1, float U_anterior_m1){
    //U(k)= q0*e(k)+q1*e(k-1)+u(k-1)
    float q0=1.9681;
    float q1= -1.8412;
    float U= q0*error_actual_m1+q1*error_anterior_m1+U_anterior_m1;
    return (U);
}



//Tiempo de muestreo
float Ts= 0.005;
//Constante proporcional
float Kp= 2.8290;
//Constante integrativa
float Ki= 1/0.05;
float control_M2=0;
float integrator= 0;

float pi_control_M2(float error_actual_m2) {
    integrator += error_actual_m2* Ts;

    control_M2 = Kp * error_actual_m2 + Ki * integrator;
    return (control_M2);
}

int main()
{

    // Initialize stdio
    stdio_init_all(); //Inicializar la comunicacion USB
    
    // Inicializar los encoder
    init_encoder();

    // Lanza el segundo core
    multicore_launch_core1(core1_main);

    //Habilitacion Driver
    gpio_init(Habi_PIN);
    gpio_set_dir(Habi_PIN, GPIO_OUT);
    gpio_put(Habi_PIN, 1); //le mando un 1 para activar el driver
    //----------------------------------------------------
 
    //Motores
    //Motor1
    // Initialize the GPIO pins connected to the DC motor
    gpio_init(MOTOR1_IN1);
    gpio_set_dir(MOTOR1_IN1, GPIO_OUT);
    gpio_put(MOTOR1_IN1, 0); 
  
    gpio_init(MOTOR1_IN2);
    gpio_set_dir(MOTOR1_IN2, GPIO_OUT); 
    gpio_put(MOTOR1_IN2, 0);
      
    // Set the GPIO pin function to PWM
    gpio_set_function(MOTOR1_PIN, GPIO_FUNC_PWM);

    // Get the PWM slice number associated with the GPIO pin
    slice_num = pwm_gpio_to_slice_num(MOTOR1_PIN);

    pwm_set_wrap(slice_num, 12499);
    
    // Start with a 0 % duty cycle
    pwm_set_chan_level(slice_num, pwm_gpio_to_channel(MOTOR1_PIN), 0); //comience apagado el motor
    
    // Enable PWM output on the slice
    pwm_set_enabled(slice_num, true);

    //Motor2
    // Initialize the GPIO pins connected to the DC motor
    //Comienza apagado
    gpio_init(MOTOR2_IN1);
    gpio_set_dir(MOTOR2_IN1, GPIO_OUT);
    gpio_put(MOTOR2_IN1, 0); //CW
  
    gpio_init(MOTOR2_IN2);
    gpio_set_dir(MOTOR2_IN2, GPIO_OUT); 
    gpio_put(MOTOR2_IN2, 0);

    // Set the GPIO pin function to PWM
    gpio_set_function(MOTOR2_PIN, GPIO_FUNC_PWM);

    // Get the PWM slice number associated with the GPIO pin
    slice_num_2 = pwm_gpio_to_slice_num(MOTOR2_PIN);

    pwm_set_wrap(slice_num_2, 12499);
     
    // Start with a 0 % duty cycle
    pwm_set_chan_level(slice_num_2, pwm_gpio_to_channel(MOTOR2_PIN), 0); //comience apagado el motor

    // Enable PWM output on the slice
    pwm_set_enabled(slice_num_2, true);
    
    //ver los ticks anteriores para el calculo de la velocidad
    volatile int32_t prev_encoder1_ticks = 0;
    volatile int32_t prev_encoder2_ticks = 0;

    volatile int32_t curr_encoder1_ticks = 0;
    volatile int32_t curr_encoder2_ticks = 0;
    
    while (true){
        sleep_ms(3000);//espera del monitor serial

        printf("ingrese el set point deseado para la velocidad del motor 1 ");
        scanf("%f",&velocidad_objetiva_M1);
        
        printf("ingrese el set point deseado para la velocidad del motor 2 ");
        scanf("%f",&velocidad_objetiva_M2);
        
        do{
            float porcentaje = Set_point_M1(velocidad_objetiva_M1);
            //printf("El set point en porcentaje es: %.2f\n", porcentaje);

            float porcentaje_M2 = Set_point_M2(velocidad_objetiva_M2);
            //printf("El set point en porcentaje es: %.2f\n", porcentaje_M2);
    
            //tiempo --> inicial y actual a travez de la fn
            absolute_time_t t_anterior, t_actual;
    
            int64_t delta_us;
            float delta_s, delta_degrees1,delta_degrees2, velocidad_m1,velocidad_m2;
    
            //====MOTOR 1=====///////
            //ticks actuales y tiempo actual
            prev_encoder1_ticks = get_encoder1_ticks();
        
             //====MOTOR 2=====///////
            prev_encoder2_ticks = get_encoder2_ticks();
            t_anterior= get_absolute_time();
    
            //calculo del error anterior
            error_actual_m1= porcentaje-velocidad_m1_porcen;
            error_actual_m2= Set_point_M2(velocidad_objetiva_M2)-velocidad_m2_porcen;
    
            //calculo de U --> debe ser un numero entre 0-1
            float U= Controlador_m1(error_actual_m1,error_anterior_m1,U_anterior_m1);
            //printf("U=%.2f\n",U);
    
            float Señal_control_2=pi_control_M2(error_actual_m2);
            //printf("U2=%.2f\n",U2);
    
            //Asignamos el valor de la señal de control como parametro en la fn para multiplicar el valor
            motor1_reverse(U);
            motor2_reverse(control_M2);
        
            sleep_ms(10);// este delay me permite contar el tiempo antes y despues para el calculo de la velocidad
    
    
            t_actual = get_absolute_time();
            curr_encoder1_ticks = get_encoder1_ticks();
            curr_encoder2_ticks = get_encoder2_ticks();
    
            //Calculamos la diferencia de tiempos para el tiempo transcurrido --> nanosegundos
            delta_us = absolute_time_diff_us(t_anterior, t_actual);
    
            //conversion a segundos
            delta_s = delta_us / 1e6f;
    
            //conversion a grados
            delta_degrees1 = ticks_to_degrees_encoder(curr_encoder1_ticks - prev_encoder1_ticks);
            delta_degrees2 = ticks_to_degrees_encoder((curr_encoder2_ticks*-1) - (prev_encoder2_ticks*-1)); //multiplicamos *-1 para volver positiva la velocidad
           
            //velocidad en rpm
            velocidad_m1 = (delta_degrees1/360) / (delta_s/60);
            velocidad_m2 = (delta_degrees2/360) / (delta_s/60);
     
            //calculo de la señal de control anterior--> estamos actualizando el valor de U --> U_anterior= U
            U_anterior_m1=U;

            //calculo del error anterior 
            error_anterior_m1= error_actual_m1;
            error_anterior_m2= error_actual_m2;
    
            printf("error en motor1:%.2f\n",error_actual_m1);
            printf("error en motor2: %.2f\n",error_actual_m2);
            
            //calculo de la velocidad en porcentaje
            velocidad_m1_porcen= velocidad_m1/RPM_M1;
            velocidad_m2_porcen= velocidad_m2/RPM_M2;
    
            //printf("velocidad en porcentaje motor 1:%.2f\n",velocidad_m1_porcen);
            //printf("velocidad en porcentaje motor 2:%.2f\n",velocidad_m2_porcen);
           
    
            printf("Motor1 FORWARD -> Ticks: %d, Velocidad: %.2f rpm\n", curr_encoder1_ticks - prev_encoder1_ticks, velocidad_m1);
            printf("\n Motor2 FORWARD -> Ticks: %d, Velocidad: %.2f rpm\n", curr_encoder2_ticks - prev_encoder2_ticks, velocidad_m2);
            //sleep_ms(1000);
    
            }while(fabs(error_actual_m1)>0.15 &&  fabs(error_actual_m2)>0.12);
       
    }
}