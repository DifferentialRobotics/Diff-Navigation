;; Auto-generated. Do not edit!


(when (boundp 'traj_utils::PolyTraj)
  (if (not (find-package "TRAJ_UTILS"))
    (make-package "TRAJ_UTILS"))
  (shadow 'PolyTraj (find-package "TRAJ_UTILS")))
(unless (find-package "TRAJ_UTILS::POLYTRAJ")
  (make-package "TRAJ_UTILS::POLYTRAJ"))

(in-package "ROS")
;;//! \htmlinclude PolyTraj.msg.html


(defclass traj_utils::PolyTraj
  :super ros::object
  :slots (_drone_id _traj_id _start_time _traj_order _yaw_order _coef_x _coef_y _coef_z _coef_yaw _duration _yaw_duration _traj_timeout ))

(defmethod traj_utils::PolyTraj
  (:init
   (&key
    ((:drone_id __drone_id) 0)
    ((:traj_id __traj_id) 0)
    ((:start_time __start_time) (instance ros::time :init))
    ((:traj_order __traj_order) 0)
    ((:yaw_order __yaw_order) 0)
    ((:coef_x __coef_x) (make-array 0 :initial-element 0.0 :element-type :float))
    ((:coef_y __coef_y) (make-array 0 :initial-element 0.0 :element-type :float))
    ((:coef_z __coef_z) (make-array 0 :initial-element 0.0 :element-type :float))
    ((:coef_yaw __coef_yaw) (make-array 0 :initial-element 0.0 :element-type :float))
    ((:duration __duration) (make-array 0 :initial-element 0.0 :element-type :float))
    ((:yaw_duration __yaw_duration) (make-array 0 :initial-element 0.0 :element-type :float))
    ((:traj_timeout __traj_timeout) 0.0)
    )
   (send-super :init)
   (setq _drone_id (round __drone_id))
   (setq _traj_id (round __traj_id))
   (setq _start_time __start_time)
   (setq _traj_order (round __traj_order))
   (setq _yaw_order (round __yaw_order))
   (setq _coef_x __coef_x)
   (setq _coef_y __coef_y)
   (setq _coef_z __coef_z)
   (setq _coef_yaw __coef_yaw)
   (setq _duration __duration)
   (setq _yaw_duration __yaw_duration)
   (setq _traj_timeout (float __traj_timeout))
   self)
  (:drone_id
   (&optional __drone_id)
   (if __drone_id (setq _drone_id __drone_id)) _drone_id)
  (:traj_id
   (&optional __traj_id)
   (if __traj_id (setq _traj_id __traj_id)) _traj_id)
  (:start_time
   (&optional __start_time)
   (if __start_time (setq _start_time __start_time)) _start_time)
  (:traj_order
   (&optional __traj_order)
   (if __traj_order (setq _traj_order __traj_order)) _traj_order)
  (:yaw_order
   (&optional __yaw_order)
   (if __yaw_order (setq _yaw_order __yaw_order)) _yaw_order)
  (:coef_x
   (&optional __coef_x)
   (if __coef_x (setq _coef_x __coef_x)) _coef_x)
  (:coef_y
   (&optional __coef_y)
   (if __coef_y (setq _coef_y __coef_y)) _coef_y)
  (:coef_z
   (&optional __coef_z)
   (if __coef_z (setq _coef_z __coef_z)) _coef_z)
  (:coef_yaw
   (&optional __coef_yaw)
   (if __coef_yaw (setq _coef_yaw __coef_yaw)) _coef_yaw)
  (:duration
   (&optional __duration)
   (if __duration (setq _duration __duration)) _duration)
  (:yaw_duration
   (&optional __yaw_duration)
   (if __yaw_duration (setq _yaw_duration __yaw_duration)) _yaw_duration)
  (:traj_timeout
   (&optional __traj_timeout)
   (if __traj_timeout (setq _traj_timeout __traj_timeout)) _traj_timeout)
  (:serialization-length
   ()
   (+
    ;; int16 _drone_id
    2
    ;; int32 _traj_id
    4
    ;; time _start_time
    8
    ;; uint8 _traj_order
    1
    ;; uint8 _yaw_order
    1
    ;; float32[] _coef_x
    (* 4    (length _coef_x)) 4
    ;; float32[] _coef_y
    (* 4    (length _coef_y)) 4
    ;; float32[] _coef_z
    (* 4    (length _coef_z)) 4
    ;; float32[] _coef_yaw
    (* 4    (length _coef_yaw)) 4
    ;; float32[] _duration
    (* 4    (length _duration)) 4
    ;; float32[] _yaw_duration
    (* 4    (length _yaw_duration)) 4
    ;; float32 _traj_timeout
    4
    ))
  (:serialize
   (&optional strm)
   (let ((s (if strm strm
              (make-string-output-stream (send self :serialization-length)))))
     ;; int16 _drone_id
       (write-word _drone_id s)
     ;; int32 _traj_id
       (write-long _traj_id s)
     ;; time _start_time
       (write-long (send _start_time :sec) s) (write-long (send _start_time :nsec) s)
     ;; uint8 _traj_order
       (write-byte _traj_order s)
     ;; uint8 _yaw_order
       (write-byte _yaw_order s)
     ;; float32[] _coef_x
     (write-long (length _coef_x) s)
     (dotimes (i (length _coef_x))
       (sys::poke (elt _coef_x i) (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
       )
     ;; float32[] _coef_y
     (write-long (length _coef_y) s)
     (dotimes (i (length _coef_y))
       (sys::poke (elt _coef_y i) (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
       )
     ;; float32[] _coef_z
     (write-long (length _coef_z) s)
     (dotimes (i (length _coef_z))
       (sys::poke (elt _coef_z i) (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
       )
     ;; float32[] _coef_yaw
     (write-long (length _coef_yaw) s)
     (dotimes (i (length _coef_yaw))
       (sys::poke (elt _coef_yaw i) (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
       )
     ;; float32[] _duration
     (write-long (length _duration) s)
     (dotimes (i (length _duration))
       (sys::poke (elt _duration i) (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
       )
     ;; float32[] _yaw_duration
     (write-long (length _yaw_duration) s)
     (dotimes (i (length _yaw_duration))
       (sys::poke (elt _yaw_duration i) (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
       )
     ;; float32 _traj_timeout
       (sys::poke _traj_timeout (send s :buffer) (send s :count) :float) (incf (stream-count s) 4)
     ;;
     (if (null strm) (get-output-stream-string s))))
  (:deserialize
   (buf &optional (ptr- 0))
   ;; int16 _drone_id
     (setq _drone_id (sys::peek buf ptr- :short)) (incf ptr- 2)
   ;; int32 _traj_id
     (setq _traj_id (sys::peek buf ptr- :integer)) (incf ptr- 4)
   ;; time _start_time
     (send _start_time :sec (sys::peek buf ptr- :integer)) (incf ptr- 4)  (send _start_time :nsec (sys::peek buf ptr- :integer)) (incf ptr- 4)
   ;; uint8 _traj_order
     (setq _traj_order (sys::peek buf ptr- :char)) (incf ptr- 1)
   ;; uint8 _yaw_order
     (setq _yaw_order (sys::peek buf ptr- :char)) (incf ptr- 1)
   ;; float32[] _coef_x
   (let (n)
     (setq n (sys::peek buf ptr- :integer)) (incf ptr- 4)
     (setq _coef_x (instantiate float-vector n))
     (dotimes (i n)
     (setf (elt _coef_x i) (sys::peek buf ptr- :float)) (incf ptr- 4)
     ))
   ;; float32[] _coef_y
   (let (n)
     (setq n (sys::peek buf ptr- :integer)) (incf ptr- 4)
     (setq _coef_y (instantiate float-vector n))
     (dotimes (i n)
     (setf (elt _coef_y i) (sys::peek buf ptr- :float)) (incf ptr- 4)
     ))
   ;; float32[] _coef_z
   (let (n)
     (setq n (sys::peek buf ptr- :integer)) (incf ptr- 4)
     (setq _coef_z (instantiate float-vector n))
     (dotimes (i n)
     (setf (elt _coef_z i) (sys::peek buf ptr- :float)) (incf ptr- 4)
     ))
   ;; float32[] _coef_yaw
   (let (n)
     (setq n (sys::peek buf ptr- :integer)) (incf ptr- 4)
     (setq _coef_yaw (instantiate float-vector n))
     (dotimes (i n)
     (setf (elt _coef_yaw i) (sys::peek buf ptr- :float)) (incf ptr- 4)
     ))
   ;; float32[] _duration
   (let (n)
     (setq n (sys::peek buf ptr- :integer)) (incf ptr- 4)
     (setq _duration (instantiate float-vector n))
     (dotimes (i n)
     (setf (elt _duration i) (sys::peek buf ptr- :float)) (incf ptr- 4)
     ))
   ;; float32[] _yaw_duration
   (let (n)
     (setq n (sys::peek buf ptr- :integer)) (incf ptr- 4)
     (setq _yaw_duration (instantiate float-vector n))
     (dotimes (i n)
     (setf (elt _yaw_duration i) (sys::peek buf ptr- :float)) (incf ptr- 4)
     ))
   ;; float32 _traj_timeout
     (setq _traj_timeout (sys::peek buf ptr- :float)) (incf ptr- 4)
   ;;
   self)
  )

(setf (get traj_utils::PolyTraj :md5sum-) "236686d226eea6f53b2f5ace710de19f")
(setf (get traj_utils::PolyTraj :datatype-) "traj_utils/PolyTraj")
(setf (get traj_utils::PolyTraj :definition-)
      "int16 drone_id
int32 traj_id
time start_time

uint8 traj_order
uint8 yaw_order
float32[] coef_x
float32[] coef_y
float32[] coef_z
float32[] coef_yaw
float32[] duration
float32[] yaw_duration
float32 traj_timeout

")



(provide :traj_utils/PolyTraj "236686d226eea6f53b2f5ace710de19f")


